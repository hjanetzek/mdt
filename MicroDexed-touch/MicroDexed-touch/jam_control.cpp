/*
   MicroDexed-touch

   The Maschine Jam's control on the unified sequencer, see jam_control.h.
   This is the reduced control of the replay onto the unified sequencer:
   what did not need the removed classic sequencer / LiveSequencer. The
   views that did (Arrange, Scene, Step, Live, Live song; STEP as a
   modifier) come back redesigned for the unified sequencer
   (port/USEQ_REBASE_PLAN.md, reimplementation list).
    - Pad view: the selected track's instrument on the pads - a drum track
      16 samples (bottom right 4 x 4), other tracks (and Shift + PAD MODE) a
      chromatic keyboard, 8 notes a row; the notes go into the unified
      sequencer's input as from a keyboard (played on the track's
      instrument, recorded while REC is armed). The pads show it under every
      sequencer tab.
    - Mute view (MUTE / SOLO held, or pinned with + SONG, which opens the
      LIVE tab's mute matrix): tracks 1..8 of the part a column each (top
      half), 9..12 on the bottom half left; pads and group buttons mute /
      solo the track.
    - group buttons: the track of the part the screen shows (LIVE tab: the
      LIVE tracks, SONG / CHAIN: the SONG tracks, else the selected track's
      part); Shift + A..D: tracks 9..12
    - SONG: the SONG tab, Shift + SONG: the LIVE tab, STEP: the PATT tab
    - PLAY, Shift + PLAY restart, REC: arm recording, TEMPO + encoder,
      Shift + TEMPO tapped: the tempo
    - BROWSE is a modifier for sounds: + SONG the performances (Shift:
      save), + a group button or a column's pad (Mute view) the track's
      instrument page, + a drum pad that sample's drum page; alone the
      selected track's instrument page, again back. On that page the
      encoder is MDT's right one (Shift: left), its push enter (back).
    - Synth view (LXR_DRUMS; while the LXR Drums page is shown): pads 1..7
      of row 1 the voices (a pad selects and plays it), scene buttons the
      voice's 8 sub pages, the strips the sub page's parameters (LED bars:
      the values)

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.
*/

#include "config.h"

#ifdef MASCHINE_JAM

#include <Arduino.h>
#include <LCDMenuLib2.h>
#include <stdio.h>
#include "UI.h"
#include "sequencer.h"                     // seq_any_running(), seq_current_bpm(), seq_set_bpm()
#include "sequencer/unified_sequencer.h"   // useq_page_tab()
#include "sequencer/unified_seq_engine.h"  // useqEngine, useq_track_dest()
#include "sequencer/unified_seq_store.h"   // useqStore
#include "sequencer/unified_seq_ui.h"      // useqSel, useq_ui_message()
#include "sequencer/unified_seq_record.h"  // useqRecorder
#include "sequencer/unified_seq_input.h"   // useq_input_note()
#include "drums.h"
#ifdef LXR_DRUMS
#include <synth_lxr.h>
#include "lxr_drums/lxrdrums.h"
extern AudioSynthLXR lxr_drums;
#endif
#include "virtual_input.h"
#include "jam_control.h"
#include "maschine_jam.h"

extern LCDMenuLib2 LCDML;
extern void handleStart(void);
extern void handleStop(void);
extern drum_config_t drum_config[NUM_DRUMSET_CONFIG];
extern uint8_t activeSample;

enum { VIEW_PAD, VIEW_MUTE, VIEW_SYNTH };
static const char* const VIEW_NAME[] = { "pad", "mute", "synth" };
static const unsigned NONE = JAM_BUTTONS;
static const uint8_t PART_TRACKS = USEQ_LIVE_TRACKS; // tracks of a part (SONG, LIVE)
static const uint8_t VELOCITY = 120;

static unsigned pinned = NONE;  // JAM_MUTE or JAM_SOLO pinned (+ SONG)

// colours of tracks
static const uint8_t HUES[8] = { JAM_RED, JAM_ORANGE, JAM_YELLOW, JAM_GREEN, JAM_CYAN, JAM_BLUE, JAM_PURPLE, JAM_WHITE };

FLASHMEM static bool page_open(LCDML_FuncPtr_pu8 func)
{
  const uint8_t id = LCDML.FUNC_getID();
  return id != 0xff && id == LCDML.OTHER_getIDFromFunction(func);
}

FLASHMEM static bool solo_mode(void)
{
  return jam_held(JAM_SOLO) || pinned == JAM_SOLO;
}

// the view on the pads: Mute while MUTE / SOLO is held or pinned, Synth
// while the LXR Drums page is shown
FLASHMEM static uint8_t shown_view(void)
{
  if (jam_held(JAM_MUTE) || jam_held(JAM_SOLO) || pinned != NONE)
    return VIEW_MUTE;
#ifdef LXR_DRUMS
  if (page_open(UI_func_lxr_drums))
    return VIEW_SYNTH;
#endif
  return VIEW_PAD;
}

// ---- tracks ----

// the part the group buttons select in: the LIVE tab shows the LIVE tracks,
// SONG and CHAIN the SONG tracks, else the selected track's part
FLASHMEM static uint8_t part_first(void)
{
  const uint8_t tab = useq_page_tab();
  if (tab == USEQ_TAB_LIVE)
    return USEQ_LIVE_FIRST;
  if (tab == USEQ_TAB_SONG || tab == USEQ_TAB_CHAIN)
    return 0;
  return useq_is_live_track(useqSel.track) ? USEQ_LIVE_FIRST : 0;
}

// group button n: the track of the part (Shift + A..D: 9..12), -1: none
FLASHMEM static int group_track(uint8_t n)
{
  const uint8_t i = jam_held(JAM_SHIFT) && n < 4 ? 8 + n : n;
  return i < PART_TRACKS ? part_first() + i : -1;
}

FLASHMEM static const UseqTrack& track(uint8_t t)
{
  return useqStore.track(t);
}

FLASHMEM static uint8_t track_dest(uint8_t t)
{
  return useq_track_dest(track(t));
}

// the sequencer page shows the change (its view draws what changed)
FLASHMEM static void seq_changed(void)
{
  const uint8_t tab = useq_page_tab();
  if (tab != 0xFF)
    useq_view_for_tab(tab)->invalidate();
}

FLASHMEM static void select_track(uint8_t t)
{
  if (t >= USEQ_NUM_TRACKS || t == useqSel.track)
    return;
  useqSel.track = t;
  seq_changed();
}

// group buttons: the selected track white (9..12: A..D blinking)
FLASHMEM static void draw_groups(void)
{
  const int selected = useqSel.track - part_first();
  for (uint8_t i = 0; i < 8; i++) {
    if (i == selected)
      jam_group(i, jam_colour(JAM_WHITE));
    else if (selected >= 8 && selected < PART_TRACKS && i == selected - 8)
      jam_group(i, jam_colour(JAM_WHITE), JAM_BLINK);
    else
      jam_group(i, jam_colour(HUES[i], 0));
  }
}

// ---- transport ----

FLASHMEM static void restart(void)
{
  if (seq_any_running())
    handleStop();
  handleStart(); // from the start (the selected song row)
}

FLASHMEM static void set_tempo(int bpm)
{
  seq_set_bpm(constrain(bpm, 50, 240));
}

// Shift + TEMPO in time: the tempo from the taps (a running average)
FLASHMEM static void tap_tempo(void)
{
  static uint32_t last, average;
  const uint32_t now = millis();
  const uint32_t interval = now - last;
  last = now;
  if (interval >= 2000 || interval < 200) { // a first tap
    average = 0;
    return;
  }
  average = average ? (average * 3 + interval) / 4 : interval;
  set_tempo(60000 / average);
}

FLASHMEM static void toggle_record(void)
{
  useqRecorder.setArmed(!useqRecorder.armed());
  useq_ui_message(useqRecorder.armed() ? "REC ARMED" : "REC OFF");
}

// ---- Mute view ----

// a pad's track in the Mute view: tracks 1..8 of the part a column each on
// the top half, 9..12 on the bottom half left; -1: none
FLASHMEM static int mute_pad_track(uint8_t x, uint8_t y)
{
  const uint8_t i = y < 4 ? x : x < 4 ? 8 + x : PART_TRACKS;
  return i < PART_TRACKS ? part_first() + i : -1;
}

FLASHMEM static uint8_t mute_colour(uint8_t t)
{
  const uint8_t flags = track(t).flags;
  const uint8_t level = flags & USEQ_TRK_SOLO ? 3 : flags & USEQ_TRK_MUTE ? 0 : 2;
  return jam_colour(HUES[(t - part_first()) % 8], level);
}

FLASHMEM static void mute_draw(void)
{
  for (uint8_t y = 0; y < 8; y++)
    for (uint8_t x = 0; x < 8; x++) {
      const int t = mute_pad_track(x, y);
      if (t < 0) {
        jam_pad(x, y, 0);
        continue;
      }
      uint8_t c = mute_colour(t);
      if ((y == 0 || y == 4) && useq_ui_track_active(t)) // the first row: notes playing
        c = jam_colour(JAM_WHITE, track(t).flags & USEQ_TRK_MUTE ? 0 : 2);
      jam_pad(x, y, c, useqEngine.mutePending(t) ? JAM_BLINK : JAM_SOLID);
    }
  for (uint8_t i = 0; i < 8; i++) {
    const int t = group_track(i);
    jam_group(i, t >= 0 ? mute_colour(t) : 0, t >= 0 && useqEngine.mutePending(t) ? JAM_BLINK : JAM_SOLID);
    jam_scene(i, 0);
  }
}

// one track soloed at a time (the engine's USEQ_TRK_SOLO); again: none
FLASHMEM static void toggle_solo(uint8_t t)
{
  const bool on = !(track(t).flags & USEQ_TRK_SOLO);
  for (uint8_t i = 0; i < USEQ_NUM_TRACKS; i++)
    useqStore.track(i).flags &= (uint8_t)~USEQ_TRK_SOLO;
  if (on)
    useqStore.track(t).flags |= USEQ_TRK_SOLO;
}

FLASHMEM static void mute_toggle(int t)
{
  if (t < 0 || t >= USEQ_NUM_TRACKS)
    return;
  if (solo_mode())
    toggle_solo(t);
  else
    useqEngine.requestMute(t, !(track(t).flags & USEQ_TRK_MUTE), USEQ_MUTE_NOW);
  seq_changed();
}

// ---- Pad view ----

static bool force_keyboard;         // Shift + PAD MODE: the keyboard on a drum track too
static uint8_t drum_first;          // drum pads: the sample on pad 1 (bottom left of the 4 x 4)
static uint8_t key_low = 36;        // keyboard: the note on the bottom left pad (C1)
static uint8_t pad_note[64];        // the note a pad held plays, 0xFF: none

FLASHMEM static bool keyboard_layout(void)
{
  return force_keyboard || track_dest(useqSel.track) != USEQ_INS_DRUM;
}

FLASHMEM static uint8_t sample_colour(int n, unsigned level = 2)
{
  return n < 0 ? jam_colour(JAM_WHITE, 0) : jam_colour(HUES[n % 7], level == 2 && n / 7 % 2 ? 3 : level);
}

// a drum pad's sample (x, y >= 4), -1: none
FLASHMEM static int drum_pad_sample(uint8_t x, uint8_t y)
{
  if (x < 4 || y < 4)
    return -1;
  const int n = drum_first + (7 - y) * 4 + (x - 4);
  return n < NUM_DRUMSET_CONFIG ? n : -1;
}

// a note on the selected track, as from a keyboard: the unified sequencer's
// input plays it on the track's instrument and records it while REC is armed
FLASHMEM static void play_note(uint8_t note, bool on)
{
  if (note <= 127)
    useq_input_note(note, on ? VELOCITY : 0, on);
}

FLASHMEM static void pad_draw(void)
{
  const bool keyboard = keyboard_layout();
  const uint8_t hue = HUES[useqSel.track % 8];
  for (uint8_t y = 0; y < 8; y++)
    for (uint8_t x = 0; x < 8; x++) {
      const bool held = pad_note[y * 8 + x] != 0xFF;
      uint8_t c = 0;
      if (keyboard) { // chromatic, 8 notes a row; C white
        const unsigned note = key_low + (7 - y) * 8 + x;
        if (note <= 127)
          c = held ? jam_colour(hue) : note % 12 == 0 ? jam_colour(JAM_WHITE, 0) : jam_colour(hue, 0);
      } else { // 16 samples, pad 1 bottom left
        const int n = drum_pad_sample(x, y);
        if (n >= 0 && drum_config[n].midinote <= 127)
          c = sample_colour(n, held ? 2 : 0);
      }
      jam_pad(x, y, c);
    }
  for (uint8_t i = 0; i < 8; i++)
    jam_scene(i, 0);
  draw_groups();
}

FLASHMEM static void pad_press(uint8_t x, uint8_t y)
{
  uint8_t note;
  if (keyboard_layout())
    note = key_low + (7 - y) * 8 + x;
  else {
    const int n = drum_pad_sample(x, y);
    if (n < 0)
      return;
    activeSample = n;
    note = drum_config[n].midinote;
  }
  if (note > 127)
    return;
  pad_note[y * 8 + x] = note;
  play_note(note, true);
}

// a pad released: its note off, whatever the view is now
FLASHMEM static bool pad_release(uint8_t pad)
{
  if (pad_note[pad] == 0xFF)
    return false;
  play_note(pad_note[pad], false);
  pad_note[pad] = 0xFF;
  return true;
}

// ---- Synth view (the LXR Drums page) ----

#ifdef LXR_DRUMS
static const uint8_t SYNTH_HUES[LXR_ENGINE_PAGES] = { JAM_RED, JAM_ORANGE, JAM_YELLOW, JAM_GREEN, JAM_CYAN, JAM_BLUE, JAM_PURPLE };

// the parameter of the selected sub page on a strip (0: none)
FLASHMEM static uint16_t synth_strip_param(unsigned strip)
{
  return lxr_engine_page_param(lxrdrums_page_voice(), lxrdrums_page_sub(), strip);
}

FLASHMEM static void synth_draw(void)
{
  const uint8_t voice = lxrdrums_page_voice(), sub = lxrdrums_page_sub();
  for (uint8_t y = 0; y < 8; y++)
    for (uint8_t x = 0; x < 8; x++)
      jam_pad(x, y, y == 0 && x < LXR_ENGINE_PAGES ? jam_colour(SYNTH_HUES[x], x == voice ? 2 : 0) : 0);
  for (uint8_t i = 0; i < 8; i++) {
    bool used = false;
    for (uint8_t slot = 0; slot < 8 && !used; slot++)
      used = lxr_engine_page_param(voice, i, slot) != 0;
    jam_scene(i, i == sub ? jam_colour(JAM_WHITE) : used ? jam_colour(JAM_WHITE, 0) : 0);

    const uint16_t param = synth_strip_param(i);
    uint8_t min, max;
    lxr_engine_param_range(param, &min, &max);
    const unsigned leds = param && max > min ? 1 + (lxr_drums.getParameter(param) - min) * 10 / (max - min) : 0;
    jam_strip(i, leds, jam_colour(SYNTH_HUES[voice], 1));
  }
  draw_groups();
}

FLASHMEM static void synth_pad(uint8_t x, uint8_t y)
{
  if (y != 0 || x >= LXR_ENGINE_PAGES)
    return;
  lxrdrums_page_select(x, lxrdrums_page_sub());
  lxr_drums.noteOn(lxrdrums_voice_track(x), VELOCITY);
}

FLASHMEM static void synth_strip(unsigned strip, int position)
{
  const uint16_t param = synth_strip_param(strip);
  if (position < 0 || !param)
    return;
  uint8_t min, max;
  lxr_engine_param_range(param, &min, &max);
  const uint8_t value = min + (position * (max - min) + 511) / 1023;
  if (value != lxr_drums.getParameter(param)) {
    lxr_drums.setParameter(param, value);
    lxrdrums_page_refresh();
  }
}
#endif

// ---- Browse: held, BROWSE + a button opens a sound's page; alone: the
// selected track's sound; on that page the encoder is MDT's ----

static LCDML_FuncPtr_pu8 browse_page; // the page BROWSE opened
static uint8_t browse_return;         // the page shown before (BROWSE again: back)
static bool browse_used;              // BROWSE held: a button pressed with it

FLASHMEM static bool browse_shown(void)
{
  return browse_page != nullptr && page_open(browse_page);
}

FLASHMEM static void browse_open(LCDML_FuncPtr_pu8 page)
{
  if (page == nullptr)
    return;
  if (!browse_shown())
    browse_return = LCDML.FUNC_getID();
  browse_page = page;
  if (!page_open(page))
    virtual_input_jump_func(page);
}

// a drum sample's page
FLASHMEM static void browse_sample(int n)
{
  if (n >= 0 && n < NUM_DRUMSET_CONFIG)
    selectSample(n); // redraws the page if shown
  browse_open(UI_func_drums);
}

// a track's instrument page, its instance selected
FLASHMEM static void browse_track(int t)
{
  if (t < 0 || t >= USEQ_NUM_TRACKS)
    return;
  select_track(t);
  browse_open(virtual_input_instrument_page(track_dest(t)));
}

// BROWSE alone: the selected track's sound, BROWSE again: back
FLASHMEM static void browse_alone(void)
{
  if (browse_shown()) {
    browse_page = nullptr;
    virtual_input_jump_id(browse_return);
  } else
    browse_track(useqSel.track);
}

// BROWSE + a pad: the sample or track under it
FLASHMEM static void browse_pad(uint8_t shown, uint8_t x, uint8_t y)
{
  if (shown == VIEW_MUTE)
    browse_track(mute_pad_track(x, y));
  else if (keyboard_layout())
    browse_track(useqSel.track);
  else if (drum_pad_sample(x, y) >= 0)
    browse_sample(drum_pad_sample(x, y));
}

// a button pressed while BROWSE is held; true: taken
FLASHMEM static bool browse_button(uint8_t shown, unsigned button)
{
  browse_used = true;
  if (button >= JAM_PAD1 && button < JAM_PAD1 + 64)
    browse_pad(shown, (button - JAM_PAD1) % 8, (button - JAM_PAD1) / 8);
  else if (button >= JAM_GROUP_A && button < JAM_GROUP_A + 8) // a track: its sound
    browse_track(group_track(button - JAM_GROUP_A));
  else if (button == JAM_SONG) // performances: load, Shift: save
    browse_open(jam_held(JAM_SHIFT) ? UI_func_save_performance : UI_func_load_performance);
  else
    return false;
  return true;
}

// ---- LEDs ----

FLASHMEM static void update_lights(uint8_t shown)
{
  const uint8_t tab = useq_page_tab();
  jam_light(JAM_LED_PLAY, seq_any_running() ? JAM_ON : JAM_DIM);
  jam_light(JAM_LED_REC, useqRecorder.armed() ? JAM_ON : JAM_DIM);
  jam_light(JAM_LED_PAD_MODE, shown == VIEW_PAD ? JAM_ON : JAM_DIM);
  jam_light(JAM_LED_SONG, tab == USEQ_TAB_SONG || tab == USEQ_TAB_LIVE ? JAM_ON : JAM_DIM);
  jam_light(JAM_LED_STEP, tab == USEQ_TAB_PATT ? JAM_ON : JAM_DIM);
  jam_light(JAM_LED_MUTE, shown == VIEW_MUTE && !solo_mode() ? JAM_ON : JAM_DIM);
  bool soloed = false;
  for (uint8_t i = 0; i < USEQ_NUM_TRACKS && !soloed; i++)
    soloed = track(i).flags & USEQ_TRK_SOLO;
  jam_light(JAM_LED_SOLO, solo_mode() || soloed ? JAM_ON : JAM_DIM);

  // usable: dim, held: on
  const struct { unsigned button, led; bool usable; } BUTTONS[] = {
    { JAM_UP, JAM_LED_UP, shown == VIEW_PAD },
    { JAM_DOWN, JAM_LED_DOWN, shown == VIEW_PAD },
    { JAM_TEMPO, JAM_LED_TEMPO, true },
    { JAM_BROWSE, JAM_LED_BROWSE, true },
    { JAM_SHIFT, JAM_LED_SHIFT, false },
  };
  for (const auto& b : BUTTONS)
    jam_light(b.led, jam_held(b.button) ? JAM_ON : b.usable ? JAM_DIM : 0);
  if (browse_shown()) // the page BROWSE opened
    jam_light(JAM_LED_BROWSE, JAM_ON);
}

// ---- for the driver ----

FLASHMEM void jam_control_attached(void)
{
  pinned = NONE;
  browse_page = nullptr;
  memset(pad_note, 0xFF, sizeof pad_note);
  drum_first = 0; // the first sample played by a note (the pitched ones are not)
  while (drum_first < NUM_DRUMSET_CONFIG - 1 && drum_config[drum_first].midinote > 127)
    drum_first++;
}

FLASHMEM void jam_control_loop(void)
{
  const uint8_t shown = shown_view();
#ifdef LXR_DRUMS
  if (shown == VIEW_SYNTH) {
    synth_draw(); // the strips too
    update_lights(shown);
    return;
  }
#endif
  if (shown == VIEW_MUTE)
    mute_draw();
  else
    pad_draw();
  for (uint8_t i = 0; i < 8; i++)
    jam_strip(i, 0, 0);
  update_lights(shown);
}

FLASHMEM void jam_control_button(unsigned button, bool on)
{
  const uint8_t shown = shown_view();
  const bool shift = jam_held(JAM_SHIFT);

  if (on && button != JAM_BROWSE && jam_held(JAM_BROWSE) && browse_button(shown, button))
    return;

  if (button >= JAM_PAD1 && button < JAM_PAD1 + 64) {
    const uint8_t x = (button - JAM_PAD1) % 8, y = (button - JAM_PAD1) / 8;
    if (!on)
      pad_release(button - JAM_PAD1);
    else if (shown == VIEW_MUTE)
      mute_toggle(mute_pad_track(x, y));
#ifdef LXR_DRUMS
    else if (shown == VIEW_SYNTH)
      synth_pad(x, y);
#endif
    else
      pad_press(x, y);
    return;
  }

#ifdef LXR_DRUMS
  if (shown == VIEW_SYNTH && button >= JAM_SCENE1 && button < JAM_SCENE1 + 8) { // the voice's sub pages
    if (on)
      lxrdrums_page_select(lxrdrums_page_voice(), button - JAM_SCENE1);
    return;
  }
#endif

  if (button >= JAM_GROUP_A && button < JAM_GROUP_A + 8) {
    if (!on)
      return;
    const int t = group_track(button - JAM_GROUP_A);
    if (shown == VIEW_MUTE)
      mute_toggle(t);
    else if (t >= 0)
      select_track(t);
    return;
  }

  if (!on) {
    if (button == JAM_BROWSE && !browse_used)
      browse_alone();
    return;
  }

  switch (button) {
  case JAM_SONG:
    if (jam_held(JAM_MUTE) || jam_held(JAM_SOLO)) { // pin (or unpin) the mode held: the mute matrix
      const unsigned held = jam_held(JAM_SOLO) ? JAM_SOLO : JAM_MUTE;
      pinned = pinned == held ? NONE : held;
      if (pinned != NONE)
        virtual_input_jump_live(1); // the LIVE tab's MTX
    } else { // the SONG tab, Shift: the LIVE tab
      pinned = NONE;
      virtual_input_jump_sequencer(shift ? USEQ_TAB_LIVE : USEQ_TAB_SONG);
    }
    break;
  case JAM_STEP: // the PATT tab (the pattern editor)
    pinned = NONE;
    virtual_input_jump_sequencer(USEQ_TAB_PATT);
    break;
  case JAM_PAD_MODE:
    if (shift) // Shift + PAD MODE: the keyboard (on drum tracks too), or back
      force_keyboard = !force_keyboard;
    pinned = NONE;
    break;
  case JAM_MUTE:
  case JAM_SOLO:
    if (pinned == button) // unpinned
      pinned = NONE;
    break;

  case JAM_PLAY:
    if (shift)
      restart();
    else if (!seq_any_running())
      handleStart();
    else
      handleStop();
    break;
  case JAM_REC:
    toggle_record();
    break;
  case JAM_TEMPO:
    if (shift)
      tap_tempo();
    break; // held: the encoder sets the tempo

  case JAM_UP:
  case JAM_DOWN:
    if (shown == VIEW_PAD) {
      const int direction = button == JAM_UP ? 1 : -1;
      if (keyboard_layout()) // an octave, Shift: a note
        key_low = constrain((int)key_low + direction * (shift ? 1 : 12), 0, 120);
      else // 16 samples, Shift: 4
        drum_first = constrain((int)drum_first + direction * (shift ? 4 : 16), 0, NUM_DRUMSET_CONFIG - 1);
    }
    break;

  case JAM_BROWSE: // a modifier, alone: on the release
    browse_used = false;
    break;
  case JAM_ENCODER_PUSH: // on the page BROWSE opened: MDT's encoder, Shift: the left one (back)
    if (browse_shown())
      virtual_input_push(shift ? ENC_L : ENC_R);
    break;
  default: break;
  }
}

FLASHMEM void jam_control_encoder(int steps)
{
  if (jam_held(JAM_TEMPO))
    set_tempo((int)(seq_current_bpm() + 0.5f) + steps);
  else if (browse_shown()) // the page BROWSE opened: MDT's encoder, Shift: the left one
    virtual_input_turn(jam_held(JAM_SHIFT) ? ENC_L : ENC_R, steps);
}

FLASHMEM void jam_control_strip(unsigned strip, int position)
{
#ifdef LXR_DRUMS
  if (shown_view() == VIEW_SYNTH)
    synth_strip(strip, position);
#endif
  // else nothing yet: the strips were the Step view's velocities (stage 5)
}

FLASHMEM void jam_control_state(char* reply, size_t size)
{
  char mutes[PART_TRACKS + 1], solo[PART_TRACKS + 1]; // the part's tracks
  const uint8_t first = part_first();
  for (uint8_t i = 0; i < PART_TRACKS; i++) {
    mutes[i] = track(first + i).flags & USEQ_TRK_MUTE ? '1' : '0';
    solo[i] = track(first + i).flags & USEQ_TRK_SOLO ? '1' : '0';
  }
  mutes[PART_TRACKS] = solo[PART_TRACKS] = '\0';
  const uint8_t tab = useq_page_tab();
  snprintf(reply, size,
           "view=%s pinned=%s bpm=%u running=%u recording=%u track=%u dest=%u tab=%d live_mode=%u "
           "mutes=%s solo=%s keyboard=%u key_low=%u drum_first=%u sample=%u browse=%u",
           VIEW_NAME[shown_view()], pinned == JAM_MUTE ? "mute" : pinned == JAM_SOLO ? "solo" : "none",
           (unsigned)(seq_current_bpm() + 0.5f), seq_any_running(), useqRecorder.armed(),
           useqSel.track + 1, track_dest(useqSel.track), tab == 0xFF ? -1 : tab, useq_live_mode(),
           mutes, solo, keyboard_layout(), key_low, drum_first, activeSample, browse_shown());
}

#endif
