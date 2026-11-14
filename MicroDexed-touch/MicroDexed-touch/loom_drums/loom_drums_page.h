// SPDX-License-Identifier: GPL-3.0-only
// The "LOOM Drums" page. This file is #included from UI.cpp (it needs UI.cpp's Editor and UI classes) and only
// when the build defines LOOM_DRUMS. See loom_drums.h for what the settings do.
//
// One page, one key at a time: pick a KEY (0..10), pick its MODEL, then edit the model's knobs (only the ones the
// model uses are shown, named as the model names them) and the key's own settings. The HIT button on screen plays
// the selected key at velocity 100.
// Settings are not saved yet: the kit is the default kit after every boot.
#pragma once
#include "loom_drums.h"
#include "loom_drums_glue.h"

namespace loom_page {

typedef AudioSynthLoomDrums D;

static uint8_t key = 0;                         // the key being edited
static uint8_t knobs = 0;                       // knob rows shown: what the key's model uses

// Editor order on the page (an editor's select_id is its index): KEY, MODEL, the knobs, then the key settings.
static constexpr uint8_t kFirstKnob = 2;
static inline uint8_t firstParam() { return kFirstKnob + knobs; }

FLASHMEM void build();                          // (re)creates the editors; below
// After the key or model changed: the number of knob rows may differ, so rebuild the page; otherwise just redraw.
FLASHMEM void refresh_layout() {
  if (D::knobCount(loom_drums().model(key)) != knobs)
    build();
  else
    ui.draw_editors(false);
}

static const D::KeyParam kParams[] = { D::P_VOLUME, D::P_PAN, D::P_MODE, D::P_DRIVE,
                                       D::P_RANDOM, D::P_SEND_REVERB, D::P_SEND_DELAY1, D::P_SEND_DELAY2 };
static const char* const kModeNames[] = { "one-shot", "gated", "loop", "choke 1", "choke 2", "choke 3" };

// ---- key and model ----

FLASHMEM int16_t key_get(Editor*) { return key; }
FLASHMEM void key_set(Editor*, int16_t v) {
  key = (uint8_t)v;
  refresh_layout();                             // every other row shows this key's values
}
FLASHMEM void key_render(Editor* e, bool refresh) {
  prepare_multi_options(e, refresh);
  char buf[16];
  snprintf(buf, sizeof buf, "[%-8.8s]", D::keyName(key));
  display.print(buf);
}

FLASHMEM int16_t model_get(Editor*) { return loom_drums().model(key); }
FLASHMEM void model_set(Editor*, int16_t v) {
  loom_drums().setModel(key, (uint8_t)v);       // loads the model's default knobs
  refresh_layout();                             // knob names, values and count change with the model
}
FLASHMEM void model_render(Editor* e, bool refresh) {
  prepare_multi_options(e, refresh);
  char buf[16];
  snprintf(buf, sizeof buf, "[%-8.8s]", D::modelName(loom_drums().model(key)));
  display.print(buf);
}

// ---- the model's knobs: K1..K8, labelled with the model's own knob names ----

FLASHMEM int16_t knob_get(Editor* e) { return loom_drums().knob(key, e->select_id - kFirstKnob); }
FLASHMEM void knob_set(Editor* e, int16_t v) { loom_drums().setKnob(key, e->select_id - kFirstKnob, (uint8_t)v); }
FLASHMEM void knob_render(Editor* e, bool) {
  const uint8_t k = e->select_id - kFirstKnob;
  char buf[16];
  snprintf(buf, sizeof buf, "%-12.12s", D::knobName(loom_drums().model(key), k));
  display.setTextSize(1);
  setCursor_textGrid_small(e->x + 10, e->y);
  display.setTextColor(GREY1, COLOR_BACKGROUND);
  display.print(buf);
  print_small_scaled_bar(e->x, e->y, e->get(), 0, 127, e->select_id, 1, NULL);
}

// ---- the key's own settings ----

FLASHMEM int16_t param_get(Editor* e) { return loom_drums().keyParam(key, kParams[e->select_id - firstParam()]); }
FLASHMEM void param_set(Editor* e, int16_t v) {
  loom_drums().setKeyParam(key, kParams[e->select_id - firstParam()], (uint8_t)v);
}
FLASHMEM void param_render(Editor* e, bool refresh) {
  if (kParams[e->select_id - firstParam()] == D::P_MODE) {
    prepare_multi_options(e, refresh);
    char buf[16];
    snprintf(buf, sizeof buf, "[%-8.8s]", kModeNames[e->get() % 6]);
    display.print(buf);
    return;
  }
  display.setTextSize(1);
  if (!refresh) {
    setCursor_textGrid_small(e->x + 10, e->y);
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(e->name);
  }
  print_small_scaled_bar(e->x, e->y, e->get(), 0, 127, e->select_id, 1, NULL);
}

// Lays the page out for the current key and model. ui.clear() keeps the selection and the edit state, so this can
// run while a value is being edited (the model row rebuilds the page under the user's hand).
FLASHMEM void build() {
  knobs = D::knobCount(loom_drums().model(key));
  ui.clear();
  ui.setCursor(1, 1);
  ui.printLn("LOOM DRUMS");

  // left column: the key, its model, the model's knobs
  ui.setCursor(1, 3);
  ui.addCustomEditor("KEY", 0, D::kKeys - 1, NULL, key_get, key_set, key_render);
  ui.addCustomEditor("MODEL", 0, D::kModels - 1, NULL, model_get, model_set, model_render);
  ui.setCursor(1, 6);
  ui.printLn("KNOBS");
  for (uint8_t k = 0; k < knobs; k++)
    ui.addCustomEditor("K", 0, 127, NULL, knob_get, knob_set, knob_render);

  // right column: the key's own settings
  ui.setCursor(30, 6);
  ui.printLn("KEY SETTINGS");
  ui.addCustomEditor("VOLUME", 0, 127, NULL, param_get, param_set, param_render);
  ui.addCustomEditor("PAN", 0, 127, NULL, param_get, param_set, param_render);
  ui.addCustomEditor("PLAY MODE", 0, 5, NULL, param_get, param_set, param_render);
  ui.addCustomEditor("DRIVE", 0, 127, NULL, param_get, param_set, param_render);
  ui.addCustomEditor("RANDOM", 0, 127, NULL, param_get, param_set, param_render);
  ui.addCustomEditor("REVERB SEND", 0, 127, NULL, param_get, param_set, param_render);
  ui.addCustomEditor("DELAY 1 SEND", 0, 127, NULL, param_get, param_set, param_render);
  ui.addCustomEditor("DELAY 2 SEND", 0, 127, NULL, param_get, param_set, param_render);

  if (generic_temp_select_menu >= ui.editorCount())      // the page may have got shorter
    generic_temp_select_menu = ui.editorCount() - 1;
  TouchButton::drawButton(GRID.X[0], GRID.Y[5], "HIT", "KEY", TouchButton::BUTTON_ACTIVE);
}

// The HIT button. A touch handler is called by the main loop right after every touch read (about every 10 ms), so a
// short tap is not missed; the page's loop section runs less often. One hit per touch: own edge detection, and the
// touch position is checked directly (TouchButton::isInArea), not through the shared flag of TouchButton::isPressed.
FLASHMEM void touch_handler() {
  static bool wasPressed = false;
  const bool pressed = TouchButton::isInArea(GRID.X[0], GRID.Y[5], TouchButton::BUTTON_SIZE_X, TouchButton::BUTTON_SIZE_Y);
  if (pressed && !wasPressed) {
#ifdef LOOM_DRUMS_DEBUG
    LOG.printf("loom drums page: HIT key %u\n", (unsigned)key);
#endif
    loom_drums().noteOn(key, 100);
  }
  wasPressed = pressed;
}

}  // namespace loom_page

FLASHMEM void UI_func_loom_drums(uint8_t param)
{
  using namespace loom_page;
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    registerTouchHandler(touch_handler);
    ui.reset();
    build();
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    ui.handle_input();
  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    unregisterTouchHandler();
    ui.clear();
  }
}
