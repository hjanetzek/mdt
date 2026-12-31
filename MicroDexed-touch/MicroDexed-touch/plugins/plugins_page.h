/*
   MicroDexed-touch: the Synth Plugins page (SYNTH_PLUGINS, plugins.h).
   Included at the end of UI.cpp (UI and Editor), next to the LXR Drums page.

   The slot, its plugin (turning switches, as KIT on the Synth Drums page;
   a plugin that doesn't fit is refused with a message), the slot's MIDI
   channel and sends, then an editor per plugin parameter, built from the
   plugin's param() descriptions. Long push: play a note (C4).
*/
#ifndef PLUGINS_PAGE_H_
#define PLUGINS_PAGE_H_

#ifdef SYNTH_PLUGINS
#include "plugins.h"
#include "mixer_strips.h"

#define pl_slot plugin_page_slot  // the slot shown (plugins.cpp: the sequencer opens the page on a slot)
static uint8_t pl_playing;   // the note of PLAY (0: none)
static char pl_status[40];   // the plugin's status line shown (API 6), "" none

static void pl_build_page(void);

// the parameter editors: the parameter's index is the editor's value
FLASHMEM static int16_t pl_param_get(Editor* e)
{
  return plugin_get_param(pl_slot, (uint8_t)(uintptr_t)e->value);
}

FLASHMEM static void pl_param_set(Editor* e, int16_t value)
{
  plugin_set_param(pl_slot, (uint8_t)(uintptr_t)e->value, value);
}

FLASHMEM static void pl_param_render(Editor* e, bool refresh)
{
  const uint8_t index = (uint8_t)(uintptr_t)e->value;
  const plugin_slot_t& s = plugin_slot[pl_slot];
  if (!s.desc)
    return;
  const mdt_param* p = s.desc->param(index);
  const int16_t value = e->get();
  if (p->values) {
    // named values: a field as the Synth Drums page's
    prepare_multi_options(e, refresh);
    char text[16], field[12];
    plugin_param_text(pl_slot, index, value, text, sizeof text);
    snprintf(field, sizeof field, "[%-6.6s]", text);
    display.print(field);
    return;
  }
  if (!refresh) {
    display.setTextSize(1);
    setCursor_textGrid_small(e->x + 10, e->y);
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(e->name);
  }
  print_small_scaled_bar(e->x, e->y, value, e->limit_min, e->limit_max, e->select_id, 1, NULL);
}

FLASHMEM static void pl_channel_text(char* field, size_t size, uint8_t channel)
{
  if (channel == MIDI_CHANNEL_OMNI)
    snprintf(field, size, "[OMNI]");
  else if (channel >= MIDI_CHANNEL_OFF)
    snprintf(field, size, "[OFF ]");
  else
    snprintf(field, size, "[ %2u ]", channel);
}

// the editors' functions (named and FLASHMEM: lambdas would be RAM1 code on the Teensy)
FLASHMEM static int16_t pl_slot_get(Editor* e) { return pl_slot; }
FLASHMEM static void pl_slot_set(Editor* e, int16_t value) { pl_slot = value; pl_build_page(); }
FLASHMEM static void pl_slot_render(Editor* e, bool refresh)
{
  prepare_multi_options(e, refresh);
  char field[8];
  snprintf(field, sizeof field, "[ %u ]", pl_slot + 1);
  display.print(field);
}
FLASHMEM static int16_t pl_plugin_get(Editor* e) { return plugin_slot[pl_slot].index; }
FLASHMEM static void pl_plugin_set(Editor* e, int16_t value)
{
  pl_playing = 0;
  plugin_select(pl_slot, value);
  pl_build_page();
}
FLASHMEM static void pl_plugin_render(Editor* e, bool refresh)
{
  prepare_multi_options(e, refresh);
  const plugin_slot_t& s = plugin_slot[pl_slot];
  char field[12];
  snprintf(field, sizeof field, "[%-8.8s]", s.desc ? s.desc->name : "NONE");
  display.print(field);
}
FLASHMEM static int16_t pl_channel_get(Editor* e) { return plugin_slot[pl_slot].midi_channel; }
FLASHMEM static void pl_channel_set(Editor* e, int16_t value)
{
  plugin_notes_off(pl_slot);
  plugin_slot[pl_slot].midi_channel = value;
}
FLASHMEM static void pl_channel_render(Editor* e, bool refresh)
{
  prepare_multi_options(e, refresh);
  char field[8];
  pl_channel_text(field, sizeof field, plugin_slot[pl_slot].midi_channel);
  display.print(field);
}
FLASHMEM static int16_t pl_play_get(Editor* e) { return pl_playing ? 1 : 0; }
FLASHMEM static void pl_play_set(Editor* e, int16_t value)
{
  // a note on, the next turn (or long push) its note off
  if (pl_playing) {
    plugin_note(pl_slot, pl_playing, 0);
    pl_playing = 0;
  } else {
    pl_playing = 60;
    plugin_note(pl_slot, pl_playing, 100);
  }
}
FLASHMEM static void pl_play_render(Editor* e, bool refresh)
{
  prepare_multi_options(e, refresh);
  display.print(pl_playing ? F("[ STOP ]") : F("[  >>  ]"));
}
FLASHMEM static void pl_send_set(Editor* e, int16_t value)
{
  *(uint8_t*)e->value = value;
  plugin_update_sends();
}
FLASHMEM static void pl_volume_set(Editor* e, int16_t value)
{
  *(uint8_t*)e->value = value;
  plugin_update_volume();
}

// the first row after the title: why the last selection failed, else the
// plugin's status line ("MISSING: ...", "loading"; API 6), as it changes
FLASHMEM static void pl_status_draw(bool force)
{
  const char* status = plugin_message[0] ? plugin_message : plugin_status(pl_slot);
  if (!force && strncmp(status, pl_status, sizeof pl_status - 1) == 0)
    return;
  snprintf(pl_status, sizeof pl_status, "%s", status);
  char field[sizeof pl_status];
  snprintf(field, sizeof field, "%-38.38s", pl_status);
  display.setTextSize(1);
  display.setTextColor(RED, COLOR_BACKGROUND);
  setCursor_textGrid_small(15, 0);
  display.print(field);
}

FLASHMEM static void pl_build_page(void)
{
  ui.clear();
  helptext_r(F("LONG PUSH: PLAY"));
  plugin_slot_t& s = plugin_slot[pl_slot];

  display.setTextSize(1);
  display.setTextColor(RED, COLOR_BACKGROUND);
  setCursor_textGrid_small(1, 0);
  display.print(F("SYNTH PLUGINS"));
  pl_status_draw(true);  // why the last selection failed (memory, ...), else the plugin's status

  ui.setCursor(1, 1);
  ui.addEditor("SLOT", 0, NUM_PLUGIN_SLOTS - 1, pl_slot_get, pl_slot_set, pl_slot_render);
  // the plugin: -1 none, then the registry; turning switches (the page is rebuilt)
  ui.setCursor(27, 1);
  ui.addEditor("PLUGIN", -1, plugin_count() - 1, pl_plugin_get, pl_plugin_set, pl_plugin_render);
  ui.setCursor(1, 2);
  ui.addEditor("MIDI CH", 0, MIDI_CHANNEL_OFF, pl_channel_get, pl_channel_set, pl_channel_render);
  ui.setCursor(27, 2);
  ui.addEditor("PLAY", 0, 1, pl_play_get, pl_play_set, pl_play_render);
  ui.enableButtonLongEditor();

  // the sends to MDT's reverb and delays
  ui.setCursor(1, 3);
  ui.addEditor("REVERB", 0, 100, &s.reverb_send, NULL, pl_send_set);
  ui.setCursor(27, 3);
  ui.addEditor("DELAY 1", 0, 100, &s.delay_send[0], NULL, pl_send_set);
  ui.setCursor(1, 4);
  ui.addEditor("VOLUME", 0, 100, &s.volume, NULL, pl_volume_set);
  ui.setCursor(27, 4);
  ui.addEditor("DELAY 2", 0, 100, &s.delay_send[1], NULL, pl_send_set);
  ui.setCursor(1, 5);
  ui.addEditor("PAN", PANORAMA_MIN, PANORAMA_MAX, &s.pan, NULL, pl_volume_set);  // a balance, 20: centre

  if (!s.desc)
    return;
  // the plugin's parameters, from its descriptions: two columns from row 6
  // (UI_MAX_EDITORS: 64 editors, 10 above)
  // the mixer strip the slot uses (mixer_strips.h: its own, or a left-out engine's)
  const uint8_t strip = mixer_strip_of_slot(pl_slot);
  if (strip != STRIP_NONE) {
    char text[16];
    snprintf(text, sizeof text, "MIXER: %s", mixer_strip_name(strip));
    display.setTextSize(1);
    setCursor_textGrid_small(27, 5);
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(text);
  }
  const uint8_t count = min((uint8_t)s.desc->num_params, (uint8_t)(UI_MAX_EDITORS - 10));
  const uint8_t rows = (count + 1) / 2;
  for (uint8_t i = 0; i < count; i++) {
    const mdt_param* p = s.desc->param(i);
    if (i == rows)
      ui.setCursor(27, 6);
    ui.addCustomEditor(p->name, p->min, p->max, (void*)(uintptr_t)i, pl_param_get, pl_param_set, pl_param_render);
  }
}

FLASHMEM void UI_func_plugins(uint8_t param)
{
  if (LCDML.FUNC_setup()) {
    encoderDir[ENC_R].reset();
    ui.reset();
    pl_playing = 0;
    pl_build_page();
    LCDML.FUNC_setLoopInterval(200);  // the plugin's status line, 5 Hz
  }
  if (LCDML.FUNC_loop()) {
    ui.handle_input();
    pl_status_draw(false);  // (a plugin loading its data in background())
  }
  if (LCDML.FUNC_close()) {
    if (pl_playing)
      plugin_note(pl_slot, pl_playing, 0);
    pl_playing = 0;
    ui.clear();
  }
}

#else

// without SYNTH_PLUGINS the menu entry is hidden (COND_synth_plugins: the same menu ids)
FLASHMEM void UI_func_plugins(uint8_t param)
{
}

#endif

#endif
