/*
   MicroDexed-touch: the LXR Drums page (LXR_DRUMS, the LXR V2 /
   OpenElixir-02 drum voices, third-party/Synth_LXR). Included at the end
   of UI.cpp (UI and Editor), as synth_drums/synth_drums_page.h.

   A voice at a time (slots 1..6, each running a drum, snare, cymbal or
   hi-hat engine, ENGINE; 7: slot 6's second trigger, the open hi-hat),
   laid out as the LXR's voice pages of its engine: 8 sub pages (oscillator,
   amp EG, modulation, FM / noise, transient, filter, LFO, mix), 4 of them on
   screen. Long push: play the voice. Kits: the slots of the banks in
   /LXRKITS (turning KIT loads the kits of all banks, SAVE opens
   UI_func_save_lxr_kit: bank, slot and name; UI_func_lxr_kits in Load/Save
   as "Name Braids": turning loads the kits, push names and saves). GLOBAL:
   morph kit, the DJ filter and limiter, the sends, the mixes (LO / HI
   volumes, split, FX bus), the note voice; FX BUS: the LXR's FX bus.
   Teensy RAM1: all functions FLASHMEM (none of them is on the audio path).
*/
#ifndef LXRDRUMS_PAGE_H_
#define LXRDRUMS_PAGE_H_

#ifdef LXR_DRUMS
#include <synth_lxr.h>
#include "dexed_sd.h"
#include "lxr_drums/lxrdrums.h"

extern AudioSynthLXR lxr_drums;

static uint8_t lx_voice = 0;  // the LXR's voice page: 0..5, 6 the open hi-hat
static uint8_t lx_half = 0;   // sub pages 0..3 or 4..7, 2: the global settings
static uint8_t lx_sub = 0;    // the sub page controllers edit (its half is shown)
static int16_t lx_slot = 0;   // the kit shown, loaded or saved last (bank * 100 + slot)
static char lx_slot_name[9];  // its kit name, "" if empty

FLASHMEM static void lx_read_slot_name(void)
{
  if (!get_sd_lxrdrums_slot_name(lx_slot, lx_slot_name))
    lx_slot_name[0] = '\0';
}

// a kit as "BANK NN", the bank name cut to width
FLASHMEM static void lx_kit_text(char* text, size_t size, int16_t kit, uint8_t width)
{
  snprintf(text, size, "%-*.*s %02d", width, width, get_sd_lxrdrums_bank_name(kit / LXRDRUMS_KIT_SLOTS),
           kit % LXRDRUMS_KIT_SLOTS);
}

// the track each voice page plays (the open hi-hat page: the open hi-hat)
static const uint8_t lx_voice_tracks[LXR_ENGINE_PAGES] = {
  LXR_TRACK_DRUM1, LXR_TRACK_DRUM2, LXR_TRACK_DRUM3, LXR_TRACK_SNARE,
  LXR_TRACK_CYMBAL, LXR_TRACK_HIHAT_CLOSED, LXR_TRACK_HIHAT_OPEN
};

FLASHMEM static void lx_build_page(void);

// the parameter editors: the LXR parameter number is the editor's value
FLASHMEM static int16_t lx_param_get(Editor* e)
{
  return lxr_drums.getParameter((uint16_t)(uintptr_t)e->value);
}

FLASHMEM static void lx_param_set(Editor* e, int16_t value)
{
  const uint16_t param = (uint16_t)(uintptr_t)e->value;
  lxr_drums.setParameter(param, value);
  if (param == lxr_engine_fx_param(0))
    lx_build_page();  // the FX type's parameters
}

FLASHMEM static void lx_label(Editor* e, bool refresh)
{
  if (!refresh) {
    display.setTextSize(1);
    setCursor_textGrid_small(e->x + 10, e->y);
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(e->name);
  }
}

FLASHMEM static void lx_param_render(Editor* e, bool refresh)
{
  const uint16_t param = (uint16_t)(uintptr_t)e->value;
  const int16_t value = e->get();
  switch (lxr_engine_param_kind(param)) {
    case LXR_KIND_TEXT:
      {
        prepare_multi_options(e, refresh);
        char text[16], field[12];
        lxr_engine_param_text(param, value, text, sizeof text);
        snprintf(field, sizeof field, "[%-6.6s]", text);
        display.print(field);
      }
      break;

    case LXR_KIND_SIGNED:
      {
        const int16_t center = lxr_engine_param_center(param);
        lx_label(e, refresh);
        print_small_scaled_bar(e->x, e->y, value - center, -center, 127 - center, e->select_id, 1, NULL);
      }
      break;

    default:
      lx_label(e, refresh);
      print_small_scaled_bar(e->x, e->y, value, e->limit_min, e->limit_max, e->select_id, 1, NULL);
      break;
  }
}

// one sub page: its category as heading, then its parameters
FLASHMEM static void lx_add_sub_page(uint8_t sub, uint8_t x, uint8_t y)
{
  uint16_t first = 0;
  for (uint8_t slot = 0; slot < 8 && !first; slot++)
    first = lxr_engine_page_param(lx_voice, sub, slot);
  if (!first)
    return;

  ui.setCursor(x, y);
  // the sub page controllers edit: white heading
  ui.printLn(lxr_engine_param_name(first, LXR_NAME_CATEGORY), sub == lx_sub ? COLOR_SYSTEXT : RED);
  for (uint8_t slot = 0; slot < 8; slot++) {
    const uint16_t param = lxr_engine_page_param(lx_voice, sub, slot);
    if (!param)
      continue;
    uint8_t min, max;
    lxr_engine_param_range(param, &min, &max);
    ui.addCustomEditor(lxr_engine_param_name(param, LXR_NAME_LONG), min, max, (void*)(uintptr_t)param,
                       lx_param_get, lx_param_set, lx_param_render);
  }
}

// the slot a voice page edits (7: slot 6)
FLASHMEM static uint8_t lx_slot_of_voice(void)
{
  return lx_voice < LXR_ENGINE_SLOTS ? lx_voice : LXR_ENGINE_SLOTS - 1;
}

// the page's own editors (named functions, not lambdas: those would not be
// in flash on the Teensy)

// KIT: the kits of all banks, turning loads the next one (the title shows its name)
FLASHMEM static int16_t lx_kit_get(Editor* e) { return lx_slot; }
FLASHMEM static void lx_kit_set(Editor* e, int16_t value)
{
  const int16_t kit = next_sd_lxrdrums_kit(lx_slot, value > lx_slot ? 1 : -1);
  if (kit >= 0 && load_sd_lxrdrums_slot(kit)) {
    lx_slot = kit;
    lx_build_page();
  }
}
FLASHMEM static void lx_kit_render(Editor* e, bool refresh)
{
  prepare_multi_options(e, refresh);
  char text[16], field[20];
  lx_kit_text(text, sizeof text, lx_slot, 8);
  snprintf(field, sizeof field, "[%s]", text);
  display.setTextColor(GREY1, COLOR_BACKGROUND);
  display.print(F("KIT "));
  setModeColor(e->select_id);
  display.print(field);
}

// a voice (7: slot 6's second trigger) as "[N OPEN ]"
FLASHMEM static void lx_print_voice(uint8_t voice)
{
  char field[12];
  snprintf(field, sizeof field, "[%u %-5.5s]", voice + 1, voice == LXR_ENGINE_PAGES - 1 ? "OPEN" : "");
  display.print(field);
}

// VOICE, its slot's ENGINE and the PAGE (half of its sub pages): the page is rebuilt
FLASHMEM static int16_t lx_voice_get(Editor* e) { return lx_voice; }
FLASHMEM static void lx_voice_set(Editor* e, int16_t value) { lx_voice = value; lx_build_page(); }
FLASHMEM static void lx_voice_render(Editor* e, bool refresh)
{
  prepare_multi_options(e, refresh);
  lx_print_voice(lx_voice);
}
FLASHMEM static int16_t lx_engine_get(Editor* e) { return lxr_drums.getEngine(lx_slot_of_voice()); }
FLASHMEM static void lx_engine_set(Editor* e, int16_t value) { lxr_drums.setEngine(lx_slot_of_voice(), value); lx_build_page(); }
FLASHMEM static void lx_engine_render(Editor* e, bool refresh)
{
  prepare_multi_options(e, refresh);
  char field[12];
  snprintf(field, sizeof field, "[%-6.6s]", lxr_engine_engine_name(lxr_drums.getEngine(lx_slot_of_voice())));
  display.print(field);
}
FLASHMEM static int16_t lx_half_get(Editor* e) { return lx_half; }
FLASHMEM static void lx_half_set(Editor* e, int16_t value)
{
  lx_half = value;
  if (lx_half < 2)
    lx_sub = lx_half * 4 + lx_sub % 4;
  lx_build_page();
}
FLASHMEM static void lx_half_render(Editor* e, bool refresh)
{
  prepare_multi_options(e, refresh);
  display.print(lx_half == 3 ? F("[FX BUS ]") : lx_half == 2 ? F("[GLOBAL ]") : lx_half ? F("[TRN-MIX]") : F("[OSC-FM ]"));
}

// PLAY (turned or long push: enableButtonLongEditor) and SAVE KIT
FLASHMEM static int16_t lx_zero_get(Editor* e) { return 0; }
FLASHMEM static void lx_play_set(Editor* e, int16_t value) { lxr_drums.noteOn(lx_voice_tracks[lx_voice], 100); }
FLASHMEM static void lx_play_render(Editor* e, bool refresh)
{
  prepare_multi_options(e, refresh);
  display.print(F("[  >>  ]"));
}
FLASHMEM static void lx_save_set(Editor* e, int16_t value) { LCDML.OTHER_jumpToFunc(UI_func_save_lxr_kit); }
FLASHMEM static void lx_save_render(Editor* e, bool refresh)
{
  prepare_multi_options(e, refresh);
  display.print(F("[ SAVE ]"));
}

// GLOBAL: the morph kit (the kits of all banks, empty slots skipped; before the first: none)
FLASHMEM static int16_t lx_morph_get(Editor* e) { return lxrdrums_morph_slot; }
FLASHMEM static void lx_morph_set(Editor* e, int16_t value)
{
  load_sd_lxrdrums_morph_slot(next_sd_lxrdrums_kit(lxrdrums_morph_slot, value > lxrdrums_morph_slot ? 1 : -1));
}
FLASHMEM static void lx_morph_render(Editor* e, bool refresh)
{
  prepare_multi_options(e, refresh);
  char text[16], field[28];
  if (lxrdrums_morph_slot < 0)
    snprintf(field, sizeof field, "[%-20s]", "NONE");
  else {
    lx_kit_text(text, sizeof text, lxrdrums_morph_slot, 8);
    snprintf(field, sizeof field, "[%s %-8.8s]", text, lxrdrums_morph_name);
  }
  display.print(field);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  display.print(F(" MORPH KIT"));  // the field is wider than the label column
}
// GLOBAL: sends, mixes, the note voice
FLASHMEM static void lx_send_set(Editor* e, int16_t value) { *(uint8_t*)e->value = value; lxrdrums_update_sends(); }
FLASHMEM static void lx_volume_set(Editor* e, int16_t value) { *(uint8_t*)e->value = value; lxrdrums_update_volume(); }
FLASHMEM static void lx_split_set(Editor* e, int16_t value) { *(uint8_t*)e->value = value; lxrdrums_update_split(); }
FLASHMEM static void lx_split_render(Editor* e, bool refresh)
{
  prepare_multi_options(e, refresh);
  display.print(lxrdrums_split == LXR_SPLIT_KIT ? F("[KIT    ]") : lxrdrums_split == LXR_SPLIT_LO ? F("[ALL LO ]") : F("[ENGINE ]"));
}
FLASHMEM static void lx_fx_mix_render(Editor* e, bool refresh)
{
  prepare_multi_options(e, refresh);
  display.print(lxrdrums_fx_mix ? F("[HI     ]") : F("[LO     ]"));
}
FLASHMEM static int16_t lx_note_get(Editor* e) { return lxrdrums_note_track; }
FLASHMEM static void lx_note_set(Editor* e, int16_t value) { lxrdrums_note_track = value; }
FLASHMEM static void lx_note_render(Editor* e, bool refresh)
{
  prepare_multi_options(e, refresh);
  lx_print_voice(lxrdrums_note_track);
}

// the parameters of a list (the FX bus, the globals), with headings: under
// their LXR categories (category: the one shown already)
FLASHMEM static void lx_add_params(const uint16_t* params, uint8_t count, bool headings, const char* category = NULL)
{
  for (uint8_t i = 0; i < count; i++) {
    const uint16_t param = params[i];
    if (!param)
      continue;
    if (headings && (category == NULL || strcmp(category, lxr_engine_param_name(param, LXR_NAME_CATEGORY)) != 0)) {
      category = lxr_engine_param_name(param, LXR_NAME_CATEGORY);
      ui.printLn(category);
    }
    uint8_t min, max;
    lxr_engine_param_range(param, &min, &max);
    ui.addCustomEditor(lxr_engine_param_name(param, LXR_NAME_LONG), min, max, (void*)(uintptr_t)param,
                       lx_param_get, lx_param_set, lx_param_render);
  }
}

FLASHMEM static void lx_build_page(void)
{
  ui.clear();
  helptext_r(F("LONG PUSH: PLAY"));

  display.setTextSize(1);
  display.setTextColor(RED, COLOR_BACKGROUND);
  setCursor_textGrid_small(1, 0);
  display.print(F("LXR DRUMS"));
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  setCursor_textGrid_small(13, 0);
  display.print(lxrdrums_kit_name);

  ui.setCursor(27, 0);
  ui.addEditor("", 0, get_sd_lxrdrums_bank_count() * LXRDRUMS_KIT_SLOTS - 1, lx_kit_get, lx_kit_set, lx_kit_render);
  ui.setCursor(1, 1);
  ui.addEditor("VOICE", 0, LXR_ENGINE_PAGES - 1, lx_voice_get, lx_voice_set, lx_voice_render);
  ui.setCursor(18, 1);
  ui.addEditor("ENGINE", 0, LXR_ENGINE_ENGINES - 1, lx_engine_get, lx_engine_set, lx_engine_render);
  ui.setCursor(36, 1);
  ui.addEditor("PAGE", 0, 3, lx_half_get, lx_half_set, lx_half_render);
  ui.setCursor(11, 20);
  ui.addEditor("PLAY", 0, 1, lx_zero_get, lx_play_set, lx_play_render);
  ui.enableButtonLongEditor();
  ui.setCursor(27, 20);
  ui.addEditor("SAVE KIT", 0, 1, lx_zero_get, lx_save_set, lx_save_render);

  if (lx_half == 3) {
    // the FX bus (the voices whose audio output is FX go through it)
    ui.setCursor(1, 2);
    ui.printLn("FX Bus");
    uint16_t params[8];
    for (uint8_t slot = 0; slot < 8; slot++)
      params[slot] = lxr_engine_fx_param(slot);
    lx_add_params(params, 8, false);
    return;
  }

  if (lx_half == 2) {
    // the settings of all voices (not in kits). Left: kit morph (the kit's
    // sound moves towards the morph kit, a kit slot, with the morph amount,
    // the first global), the globals under their LXR categories, the sends
    // to MDT's reverb and delays
    ui.setCursor(1, 2);
    ui.printLn("Morph");
    ui.addEditor("", -1, get_sd_lxrdrums_bank_count() * LXRDRUMS_KIT_SLOTS - 1, lx_morph_get, lx_morph_set, lx_morph_render);
    lx_add_params(lxr_engine_globals, LXR_ENGINE_GLOBALS, true, lxr_engine_param_name(lxr_engine_globals[0], LXR_NAME_CATEGORY));
    ui.printLn("Sends");
    ui.addEditor("REVERB", 0, 100, &lxrdrums_reverb_send, NULL, lx_send_set);
    ui.addEditor("DELAY 1", 0, 100, &lxrdrums_delay_send[0], NULL, lx_send_set);
    ui.addEditor("DELAY 2", 0, 100, &lxrdrums_delay_send[1], NULL, lx_send_set);
    // right (below the morph kit's wide field): the two mixes (the LXR's two
    // outputs, both on the mixer page's LXR strip), their volumes and which
    // voices play in LO and HI; the voice the instrument "LXR NOTE" plays
    // (the sequencer, its MIDI channel)
    ui.setCursor(27, 5);
    ui.printLn("Mixer");
    ui.addEditor("LO", 0, 100, &lxrdrums_volume[0], NULL, lx_volume_set);
    ui.addEditor("HI", 0, 100, &lxrdrums_volume[1], NULL, lx_volume_set);
    ui.addEditor("SPLIT", 0, LXR_SPLIT_MODES - 1, &lxrdrums_split, NULL, lx_split_set, lx_split_render);
    ui.addEditor("FX MIX", 0, 1, &lxrdrums_fx_mix, NULL, lx_split_set, lx_fx_mix_render);
    ui.printLn("Instrument");
    ui.addEditor("NOTE VOICE", 0, LXR_ENGINE_TRACKS - 1, lx_note_get, lx_note_set, lx_note_render);
    return;
  }

  // 4 sub pages: left and right column, top and bottom
  const uint8_t sub = lx_half * 4;
  lx_add_sub_page(sub + 0, 1, 2);
  lx_add_sub_page(sub + 1, 27, 2);
  lx_add_sub_page(sub + 2, 1, 11);
  lx_add_sub_page(sub + 3, 27, 11);
}

FLASHMEM uint8_t lxrdrums_page_voice(void) { return lx_voice; }
FLASHMEM uint8_t lxrdrums_page_sub(void) { return lx_sub; }
FLASHMEM uint8_t lxrdrums_voice_track(uint8_t voice) { return voice < LXR_ENGINE_PAGES ? lx_voice_tracks[voice] : 0; }

FLASHMEM bool lxrdrums_page_open(void)
{
  return LCDML.FUNC_getID() == LCDML.OTHER_getIDFromFunction(UI_func_lxr_drums);
}

FLASHMEM void lxrdrums_page_select(uint8_t voice, uint8_t sub)
{
  if (voice >= LXR_ENGINE_PAGES || sub >= LXR_ENGINE_SUB_PAGES || (voice == lx_voice && sub == lx_sub))
    return;
  lx_voice = voice;
  lx_sub = sub;
  lx_half = sub / 4;
  if (lxrdrums_page_open())
    lx_build_page();
}

FLASHMEM void lxrdrums_page_refresh(void)
{
  if (lxrdrums_page_open())
    ui.draw_editors(true);
}

// a controller's preset step (My Kontrol): the next (dir 1) or previous (-1)
// kit of all banks, loaded (the page redrawn if open); its name as "BANK NN
// NAME" in name. false: no kit.
FLASHMEM bool lxrdrums_kit_step(int8_t dir, char* name, size_t size)
{
  const int16_t kit = next_sd_lxrdrums_kit(lx_slot, dir);
  if (kit < 0 || !load_sd_lxrdrums_slot(kit))
    return false;
  lx_slot = kit;
  char text[16];
  lx_kit_text(text, sizeof text, lx_slot, 8);
  snprintf(name, size, "%s %s", text, lxrdrums_kit_name);
  if (lxrdrums_page_open())
    lx_build_page();
  return true;
}

FLASHMEM void UI_func_lxr_drums(uint8_t param)
{
  if (LCDML.FUNC_setup()) {
    encoderDir[ENC_R].reset();
    ui.reset();
    lx_build_page();
  }
  if (LCDML.FUNC_loop()) {
    ui.handle_input();
  }
  if (LCDML.FUNC_close()) {
    ui.clear();
  }
}

// the kit slots of all banks: the slot (encoder), push: its name (encoder or
// touch typewriter), push: saved, as the other name pages
// (UI_func_set_braids_name). load: turning loads the kits (Load/Save, "LXR
// Kits"); without: saving the kit played (the LXR Drums page's SAVE)
FLASHMEM static void lx_kit_page(bool load)
{
  static uint8_t mode;  // 0: slot, 2: name, 0xff: saved
  if (LCDML.FUNC_setup()) {
    encoderDir[ENC_R].reset();
    registerTouchHandler(handle_generic_virtual_typewriter_touch);
    display.fillScreen(COLOR_BACKGROUND);
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    mode = 0;
    setCursor_textGrid(1, 1);
    if (load)
      display.print(F("LXR Kits"));
    else
      display.print(F("Save LXR Kit"));
    helptext_r(load ? F("ENC[R]: LOAD, PUSH: NAME+SAVE") : F("SELECT KIT SLOT WITH ENC[R]"));
    scan_sd_lxrdrums_banks();
    lx_slot = constrain(lx_slot, 0, get_sd_lxrdrums_bank_count() * LXRDRUMS_KIT_SLOTS - 1);
    lx_read_slot_name();
  }
  if (LCDML.FUNC_loop()) {
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned) {
      if (mode == 0) {
        lx_slot = constrain(lx_slot + e.dir * e.speed, 0, get_sd_lxrdrums_bank_count() * LXRDRUMS_KIT_SLOTS - 1);
        lx_read_slot_name();
        if (load && lx_slot_name[0])
          load_sd_lxrdrums_slot(lx_slot);
      }
      else if (mode == 2)
        UI_select_name(2, 4, 8, false);
    }
    else if (e.pressed) {
      if (mode == 2) {
        if (UI_select_name(2, 4, 8, false)) {
          mode = 0xff;
          strncpy(lxrdrums_kit_name, edit_string_global, sizeof(lxrdrums_kit_name) - 1);
          lxrdrums_kit_name[sizeof(lxrdrums_kit_name) - 1] = '\0';
          for (int i = strlen(lxrdrums_kit_name) - 1; i >= 0 && lxrdrums_kit_name[i] == ' '; i--)
            lxrdrums_kit_name[i] = '\0';  // the name editor pads with spaces
          const bool ok = save_sd_lxrdrums_slot(lx_slot);
          lx_read_slot_name();
          if (ok)
            print_OK();
          delay(MESSAGE_WAIT_TIME);
          if (load) {
            LCDML.FUNC_goBackToMenu();
            return;
          }
          LCDML.OTHER_jumpToFunc(UI_func_lxr_drums);
          return;
        }
      }
      else if (mode == 0) {
        // the name to edit: the kit's
        mode = 2;
        strcpy(edit_string_global, lxrdrums_kit_name);
        helptext_r(F("USE ENC[R] OR TOUCH TO EDIT"));
        UI_select_name(2, 4, 8, true);
        virtual_typewriter_init(0);
        virtual_typewriter_active = true;
      }
    }

    if (mode == 0) {
      // the slot and its kit (as the other name pages), the bank after the title
      setCursor_textGrid(1, 2);
      display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);
      print_formatted_number(lx_slot % LXRDRUMS_KIT_SLOTS, 2);
      display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
      show(2, 4, 8, lx_slot_name[0] ? lx_slot_name : "-EMPTY-");
      display.setTextColor(GREY1, COLOR_BACKGROUND);
      show(1, 16, 8, get_sd_lxrdrums_bank_name(lx_slot / LXRDRUMS_KIT_SLOTS));
    }
  }
  if (LCDML.FUNC_close()) {
    encoderDir[ENC_R].reset();
    unregisterTouchHandler();
    virtual_typewriter_active = false;
    display.fillScreen(COLOR_BACKGROUND);
  }
}

FLASHMEM void UI_func_save_lxr_kit(uint8_t param)
{
  lx_kit_page(false);
}

FLASHMEM void UI_func_lxr_kits(uint8_t param)
{
  lx_kit_page(true);
}

#else

// without LXR_DRUMS the menu entries are hidden (COND_lxr_drums, COND_hide)
FLASHMEM void UI_func_lxr_drums(uint8_t param)
{
}

FLASHMEM void UI_func_save_lxr_kit(uint8_t param)
{
}

FLASHMEM void UI_func_lxr_kits(uint8_t param)
{
}

#endif

#endif
