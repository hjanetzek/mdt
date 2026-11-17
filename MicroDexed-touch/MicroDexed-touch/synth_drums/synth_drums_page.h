// SPDX-License-Identifier: GPL-3.0-only
// The "Synth Drums" page. This file is #included from UI.cpp (it needs UI.cpp's Editor and UI classes) and only
// when the build defines SYNTH_DRUMS. See synth_drums.h for what the settings do.
//
// One page, one key at a time. The top row works like the Braids page, left to right, all selectable with the
// right encoder (click = edit or act):
//   KIT   "00:name" is the performance's own kit ("00:(perf)" if it has no name), "07:name" a copy of global preset
//         07 (green / red). Click, turn
//         to a slot (00 = the performance's kit, 01..99 = global presets; the field shows the slot's name or
//         "(empty)"), click again to load it.
//   SAVE  click, turn to a slot (00 = cancel), click again to save the kit there. While you turn, the kit field
//         shows what is in that slot (red = it will be overwritten, green = empty).
//   NAME  the kit's name (typewriter page).
//   PERF  back to the performance's own kit (lit while there is one to go back to).
// The same four can be tapped. Short messages (empty slot, saved...) show in the kit field until the next move.
// Below: the key's MODEL and MIDI NOTE, the model's knobs (only the ones the model uses, named as the model names
// them) and the key's own settings: mix, envelope and filter, the same for every model. At the bottom, one button per key (1..11, with its note): it plays the key and
// shows its page.
// Row 2 lists the notes that reached the drums' MIDI channel but belong to no key. The twelfth button, ASSIGN, shows
// one of them (tap: the next one); holding it for 2 seconds sets that note on the selected key.
// The kit is saved with the performance (synthdrm.json, see dexed_sd.cpp).
#pragma once
#include "synth_drums.h"
#include "synth_drums_glue.h"

namespace synth_page {

typedef AudioSynthDrums D;

static uint8_t key = 0;                         // the key being edited
static uint8_t knobs = 0;                       // knob rows shown: what the key's model uses
static int8_t built_sk = -2;                     // which knob row was built as the sample row (-1: none)
static uint8_t preset = 0;                      // the slot the KIT row browses (0 = the performance's kit)
static uint8_t save_slot = 0;                   // the slot the SAVE row browses (0 = cancel)
static uint8_t cand = 0;                        // the missed note the ASSIGN button shows (index into the list)
static char row2[56] = "";                      // a message for row 2 (an assignment); else it lists the missed notes
static uint8_t seen_missed_ver = 0;
static bool naming = false;                     // the page is showing the kit-name editor
static char msg[16] = "";                       // a short message shown in the kit field until the next move
static uint8_t cached_slot = 255;               // name of a browsed slot, read from the SD card when it changes
static char cached_name[SYNTH_DRUMS_NAME_LEN + 1] = "";
static bool cached_used = false;

enum Action : uint8_t { A_LOAD, A_SAVE, A_NAME, A_PERF };
// Editor order on the page (an editor's select_id is its index): the top row KIT, SAVE, NAME, PERF; MODEL, NOTE;
// the knobs; then the key settings.
enum : uint8_t { ID_KIT = 0, ID_SAVE, ID_NAME, ID_PERF, ID_MODEL, ID_NOTE, kFirstKnob };
static inline uint8_t firstParam() { return kFirstKnob + knobs; }

// Top row layout (small-font columns) and its touch strips (pixels, 6 per column).
static constexpr uint8_t kKitCol = 13, kSaveCol = 29, kNameCol = 38, kPerfCol = 44;
static constexpr uint8_t kTopY = 0, kTopH = 26;

FLASHMEM void do_action(uint8_t what);          // below
FLASHMEM void build(bool full = false);         // (re)creates the editors; below
FLASHMEM void draw_key_buttons();               // below

// After the key or model changed: the number of knob rows may differ, so rebuild the page; otherwise just redraw.
FLASHMEM void refresh_layout() {
  // another number of knobs, or the first knob row changing between a plain knob and the sample row: rebuild
  if (D::knobCount(synth_drums().model(key)) != knobs || D::sampleKnob(synth_drums().model(key)) != built_sk)
    build();
  else
    ui.draw_editors(false);
}

// The key's own settings, in editor order: the mix settings (right column), then the filter (left column, under the
// knobs), then the envelope (right column, under the mix settings). They are the same for every model.
static const D::KeyParam kParams[] = { D::P_VOLUME, D::P_PAN, D::P_MODE, D::P_DRIVE,
                                       D::P_RANDOM, D::P_SEND_REVERB, D::P_SEND_DELAY1, D::P_SEND_DELAY2,
                                       D::P_CUTOFF, D::P_RESONANCE, D::P_FILTER_ENV, D::P_FILTER_TYPE,
                                       D::P_ATTACK, D::P_HOLD, D::P_DECAY, D::P_LAG };
static const char* const kModeNames[] = { "one-shot", "gated", "loop", "choke 1", "choke 2", "choke 3" };
static const char* const kFilterNames[] = { "off", "lowpass", "highpass", "bandpass" };

// A model's name in at most 5 letters, for the key buttons (index = model number, see AudioSynthDrums::modelName).
static const char* short_model_name(uint8_t model) {
  static const char* const n[D::kModels] = { "kick", "snare", "hat", "clap", "shake", "tamb", "strng", "conga", "tom", "fm",
                                             "xkick", "xsnr", "xhat", "xclap", "xtom", "xrim", "xfm", "xnois", "clang", "sophi",
                                             "9kick", "9snr", "9tom", "9rim", "9clap", "smpl", "9hat", "9open", "9ride", "9crsh" };
  return model < D::kModels ? n[model] : "";
}

static void note_name(uint8_t n, char* out) {   // "C#2" (MIDI note 36 = C1)
  static const char* const names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
  snprintf(out, 8, "%s%d", names[n % 12], (int)(n / 12) - 1);
}

// ---- slots ----

static void set_msg(const char* m) { strlcpy(msg, m, sizeof msg); }
static void read_slot(uint8_t s) {
  if (cached_slot == s) return;
  cached_slot = s;
  cached_used = s > 0 && get_sd_synth_drums_preset_name(s, cached_name);
}
static void forget_slot() { cached_slot = 255; }   // after a save: read the name again

static inline bool editing(uint8_t id) { return global_edit_state == 1 && generic_temp_select_menu == id; }

// ---- model ----

FLASHMEM int16_t model_get(Editor*) { return synth_drums().model(key); }
FLASHMEM void model_set(Editor*, int16_t v) {
  synth_drums().setModel(key, (uint8_t)v);       // loads the model's default knobs
  const int8_t sk = D::sampleKnob((uint8_t)v);
  if (sk >= 0) synth_drums().setSampleName(key, drum_config[synth_drums().knob(key, sk)].name);
  draw_key_buttons();                           // the key's button names its model
  refresh_layout();                             // knob names, values and count change with the model
}
FLASHMEM void model_render(Editor* e, bool refresh) {
  prepare_multi_options(e, refresh);
  char buf[16];
  snprintf(buf, sizeof buf, "[%-8.8s]", D::modelName(synth_drums().model(key)));
  display.print(buf);
}

// ---- the MIDI note that plays the key (so the kit can follow any drum map) ----

FLASHMEM int16_t note_get(Editor*) { return synth_drums().note(key); }
FLASHMEM void note_set(Editor*, int16_t v) {
  synth_drums().setNote(key, (uint8_t)v);
  draw_key_buttons();                           // the key's button shows its note
}
FLASHMEM void note_render(Editor* e, bool refresh) {
  prepare_multi_options(e, refresh);
  const uint8_t n = synth_drums().note(key);
  char name[8];
  note_name(n, name);
  char buf[16];
  snprintf(buf, sizeof buf, "[%3u %-4s]", (unsigned)n, name);
  display.print(buf);
}

// ---- the top row ----

// KIT: the current kit ("00:name" is the performance's own, "07:name" a copy of global preset 07); while it is being
// edited, the slot being browsed; while SAVE is being edited, what is in the slot SAVE points at.
FLASHMEM int16_t kit_get(Editor*) { return preset; }
FLASHMEM void kit_set(Editor*, int16_t v) { preset = (uint8_t)v; }   // browsing only: loaded when the edit is left

// "07:Nylon", "07:(empty)", "00:(perf)": what a slot holds. Slot 00 is the performance's own kit.
static void slot_text(uint8_t slot, char* out, size_t n, bool* used) {
  const char* name;
  bool u = true;
  if (slot == 0) {
    // the performance's kit is the stashed one while a global preset is loaded, else the current one
    if (synth_drums_has_stash()) name = synth_drums_stash_name();
    else if (synth_drums_kit_source == SYNTH_DRUMS_FROM_PERFORMANCE) name = synth_drums_kit_name;
    else name = "";
    if (!name[0]) name = "(perf)";
  } else {
    read_slot(slot);
    u = cached_used;
    name = !u ? "(empty)" : cached_name[0] ? cached_name : "(no name)";
  }
  snprintf(out, n, "%02u:%-10.10s", (unsigned)slot, name);
  if (used) *used = u;
}

FLASHMEM void kit_render(Editor* e, bool) {
  display.setTextSize(1);
  setModeColor(e->select_id);
  setCursor_textGrid_small(e->x, e->y);
  char buf[24];
  const bool kit_edit = editing(ID_KIT), save_edit = editing(ID_SAVE);
  if (save_edit) {                               // the selection colours belong to the SAVE field
    if (save_slot == 0) {
      display.setTextColor(GREY1, COLOR_BACKGROUND);
      snprintf(buf, sizeof buf, "%-13s", "-- cancel --");
    } else {
      bool used;
      slot_text(save_slot, buf, sizeof buf, &used);
      display.setTextColor(used ? RED : GREEN, COLOR_BACKGROUND);   // red: will be overwritten
    }
    display.print(buf);
    return;
  }
  if (kit_edit) {
    slot_text(preset, buf, sizeof buf, nullptr);
    display.print(buf);
    return;
  }
  if (msg[0]) {
    display.setTextColor(RED, COLOR_BACKGROUND);
    snprintf(buf, sizeof buf, "%-13.13s", msg);
    display.print(buf);
    return;
  }
  const bool perf = synth_drums_kit_source == SYNTH_DRUMS_FROM_PERFORMANCE;
  if (generic_temp_select_menu != e->select_id) display.setTextColor(perf ? GREEN : RED, COLOR_BACKGROUND);
  slot_text(perf ? 0 : synth_drums_kit_source, buf, sizeof buf, nullptr);
  display.print(buf);
}

// SAVE: shows the slot while it is being browsed.
FLASHMEM int16_t save_get(Editor*) { return save_slot; }
FLASHMEM void save_set(Editor*, int16_t v) {
  save_slot = (uint8_t)v;
  ui.draw_editors(false);                       // the kit field previews the slot
}
FLASHMEM void save_render(Editor* e, bool) {
  display.setTextSize(1);
  setModeColor(e->select_id);
  setCursor_textGrid_small(e->x, e->y);
  char buf[12];
  if (editing(ID_SAVE)) {
    if (save_slot == 0) snprintf(buf, sizeof buf, "SAVE --");
    else snprintf(buf, sizeof buf, "SAVE %02u", (unsigned)save_slot);
  } else {
    snprintf(buf, sizeof buf, "SAVE   ");
  }
  display.print(buf);
}

// NAME and PERF only act when clicked (see the page loop) or tapped.
FLASHMEM int16_t action_get(Editor*) { return 0; }
FLASHMEM void action_set(Editor*, int16_t) {}
FLASHMEM void name_render(Editor* e, bool) {
  display.setTextSize(1);
  setModeColor(e->select_id);
  setCursor_textGrid_small(e->x, e->y);
  display.print(F("NAME"));
}
FLASHMEM void perf_render(Editor* e, bool) {
  display.setTextSize(1);
  setModeColor(e->select_id);
  if (generic_temp_select_menu != e->select_id)
    display.setTextColor(synth_drums_has_stash() ? GREEN : GREY2, COLOR_BACKGROUND);   // lit: a kit to go back to
  setCursor_textGrid_small(e->x, e->y);
  display.print(F("PERF"));
}

// ---- the sample knob (the sample model's first, the 909 cymbals' fifth): a slot of MicroDexed-touch's drum table ----
// The kit remembers the NAME of the sample it was made with. The row shows that name (red with a "?" if the slot has no
// data, or holds a sample of another name: the kit then plays whatever the slot holds, nothing if it is empty), so a
// missing sample can be found and loaded again by hand.

static inline uint8_t sample_knob() { return (uint8_t)D::sampleKnob(synth_drums().model(key)); }   // (only called on a sample row)
FLASHMEM int16_t sample_get(Editor*) { return synth_drums().knob(key, sample_knob()); }
FLASHMEM void sample_set(Editor*, int16_t v) {
  synth_drums().setKnob(key, sample_knob(), (uint8_t)v);
  synth_drums().setSampleName(key, drum_config[v].name);
}
FLASHMEM void sample_render(Editor* e, bool refresh) {
  const uint8_t raw = synth_drums().knob(key, sample_knob());
  const uint8_t idx = raw < NUM_DRUMSET_CONFIG ? raw : NUM_DRUMSET_CONFIG - 1;
  const drum_config_t& c = drum_config[idx];
  const bool loaded = c.drum_data != nullptr && c.len > 0;
  const char* want = synth_drums().sampleName(key);
  const bool same = !want[0] || strcmp(want, c.name) == 0;
  char buf[24];
  display.setTextSize(1);
  // the slot number (this is what the selection highlights), then the sample's name right after it: "053 Kick 808".
  // In red, "!" before the name: nothing is loaded in the slot; "?": the slot holds a sample of another name.
  setModeColor(e->select_id);
  setCursor_textGrid_small(e->x, e->y);
  snprintf(buf, sizeof buf, "%03u", (unsigned)idx);
  display.print(buf);
  const bool bad = !loaded || !same;
  display.setTextColor(bad ? RED : GREY1, COLOR_BACKGROUND);
  setCursor_textGrid_small(e->x + 3, e->y);
  snprintf(buf, sizeof buf, "%c%-16.16s ", !loaded ? '!' : !same ? '?' : ' ', want[0] ? want : c.name);
  display.print(buf);
}

// ---- the model's knobs: K1..K8, labelled with the model's own knob names ----

FLASHMEM int16_t knob_get(Editor* e) { return synth_drums().knob(key, e->select_id - kFirstKnob); }
FLASHMEM void knob_set(Editor* e, int16_t v) { synth_drums().setKnob(key, e->select_id - kFirstKnob, (uint8_t)v); }
FLASHMEM void knob_render(Editor* e, bool) {
  const uint8_t k = e->select_id - kFirstKnob;
  char buf[24];
  snprintf(buf, sizeof buf, "%-18.18s", D::knobName(synth_drums().model(key), k));   // (as wide as the sample row's name, so nothing of it is left)
  display.setTextSize(1);
  display.setTextColor(GREY1, COLOR_BACKGROUND);
  // The number, the bar and the label leave two one-character gaps that nothing else draws (after the number, and
  // between the bar and the label); the sample row's name runs over them, so clear them here.
  setCursor_textGrid_small(e->x + 3, e->y);
  display.print(" ");
  setCursor_textGrid_small(e->x + 9, e->y);
  display.print(" ");
  setCursor_textGrid_small(e->x + 10, e->y);
  display.print(buf);
  print_small_scaled_bar(e->x, e->y, e->get(), 0, 127, e->select_id, 1, NULL);
}

// ---- the key's own settings ----

FLASHMEM int16_t param_get(Editor* e) { return synth_drums().keyParam(key, kParams[e->select_id - firstParam()]); }
FLASHMEM void param_set(Editor* e, int16_t v) {
  synth_drums().setKeyParam(key, kParams[e->select_id - firstParam()], (uint8_t)v);
}
// ---- real units for the time and frequency settings ----
// (the key's times run 1 ms .. 10 s and its cutoff 50 Hz .. 20 kHz, both exponential: the engine's key_secs() and
//  key_post() in loom_drumline.c)

static void fmt_time(char* out, size_t n, float secs) {
  const int t = (int)(secs * 10000.0f + 0.5f);              // tenths of a millisecond
  if (t < 100) snprintf(out, n, "%d.%d ms", t / 10, t % 10);                       // under 10 ms
  else if (t < 10000) snprintf(out, n, "%d ms", (t + 5) / 10);                     // under 1 s
  else { const int d = (t + 500) / 1000; snprintf(out, n, "%d.%d s", d / 10, d % 10); }   // seconds
}
static float key_secs(int v) { return v <= 0 ? 0.0f : 0.001f * exp2f((float)v * (13.2877124f / 127.0f)); }

// The value of a setting as a short text, or false if it is drawn as a bar.
static bool param_text(D::KeyParam p, int v, char* out, size_t n) {
  switch (p) {
    case D::P_MODE: snprintf(out, n, "%s", kModeNames[v % 6]); return true;
    case D::P_FILTER_TYPE: snprintf(out, n, "%s", kFilterNames[v % 4]); return true;
    case D::P_ATTACK:
    case D::P_HOLD:
      if (v == 0) snprintf(out, n, "off"); else fmt_time(out, n, key_secs(v));
      return true;
    case D::P_DECAY:
      if (v >= 127) snprintf(out, n, "model");          // off: the model's own length
      else fmt_time(out, n, key_secs(v));
      return true;
    case D::P_LAG:                                      // 0 .. 60 ms
      if (v == 0) snprintf(out, n, "off");
      else { const int t = v * 600 / 127; snprintf(out, n, "%d.%d ms", t / 10, t % 10); }
      return true;
    case D::P_CUTOFF: {
      const float hz = 50.0f * exp2f((float)v * (8.64385619f / 127.0f));
      if (hz < 1000.0f) snprintf(out, n, "%d Hz", (int)(hz + 0.5f));
      else { const int k = (int)(hz / 100.0f + 0.5f); snprintf(out, n, "%d.%d kHz", k / 10, k % 10); }
      return true;
    }
    default: return false;
  }
}

// PAN and FILTER ENV run from -64 to +63 around a centre (64) and are drawn as the DRUMS page draws its PAN: a signed
// two-digit number and a marker that moves along a small bar.
static void signed_render(Editor* e, bool refresh) {
  display.setTextSize(1);
  if (!refresh) {
    setCursor_textGrid_small(e->x + 10, e->y);
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(e->name);
  }
  print_small_scaled_bar(e->x, e->y, e->get() - 64, -64, 63, e->select_id, 1, NULL);
}

FLASHMEM void param_render(Editor* e, bool refresh) {
  const D::KeyParam p = kParams[e->select_id - firstParam()];
  if (p == D::P_FILTER_ENV || p == D::P_PAN) {
    signed_render(e, refresh);
    return;
  }
  char text[16];
  if (param_text(p, e->get(), text, sizeof text)) {
    prepare_multi_options(e, refresh);              // always the same 10 characters, so nothing is left behind
    char buf[16];
    snprintf(buf, sizeof buf, "[%-8.8s]", text);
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

// Two rows of six buttons at the bottom: keys 1..6 and 7..11. The selected key is lit; each shows its note.
static inline void key_button_pos(uint8_t k, int& x, int& y) {
  x = GRID.X[k % 6];
  y = GRID.Y[4 + k / 6];
}
static uint32_t lit_until[D::kKeys] = {};         // a key lights green for a moment after it is hit (0 = not lit)
static uint8_t seen_hits[D::kKeys] = {};
FLASHMEM void draw_key_button(uint8_t k) {
  {
    int x, y;
    key_button_pos(k, x, y);
    // "3:hat": the button has room for 7 letters, so a two-digit key gets 4 letters of the name
    char num[12], note[8];
    snprintf(num, sizeof num, k + 1 < 10 ? "%u:%.5s" : "%u:%.4s", (unsigned)(k + 1), short_model_name(synth_drums().model(k)));
    note_name(synth_drums().note(k), note);
    TouchButton::drawButton(x, y, num, note, lit_until[k] ? TouchButton::BUTTON_HIGHLIGHTED
                            : k == key ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
  }
}
FLASHMEM void draw_key_buttons() {
  for (uint8_t k = 0; k < D::kKeys; k++) draw_key_button(k);
}

// ---- notes that no key plays: the list in row 2 and the ASSIGN button ----

FLASHMEM void draw_row2() {
  char buf[64];
  const uint8_t n = synth_drums_missed_count();
  if (row2[0]) {
    snprintf(buf, sizeof buf, "%-52.52s", row2);
  } else if (n == 0) {
    snprintf(buf, sizeof buf, "%-52s", "");
  } else {
    // "NO KEY: C1 [D1] E1 +2": as many notes as fit, the one on the ASSIGN button in brackets
    int len = snprintf(buf, sizeof buf, "NO KEY:");
    uint8_t shown = 0;
    for (uint8_t i = 0; i < n; i++) {
      char nm[8];
      note_name(synth_drums_missed_note(i), nm);
      const int need = (int)strlen(nm) + 3;                       // a space, the name and maybe brackets
      if (len + need + (i + 1 < n ? 4 : 0) > 52) break;           // leave room for "+n"
      len += snprintf(buf + len, sizeof buf - len, i == cand ? " [%s]" : " %s", nm);
      shown++;
    }
    if (shown < n) len += snprintf(buf + len, sizeof buf - len, " +%u", (unsigned)(n - shown));
    while (len < 52) buf[len++] = ' ';
    buf[len] = 0;
  }
  display.setTextSize(1);
  display.setTextColor(GREY1, COLOR_BACKGROUND);
  setCursor_textGrid_small(1, 2);
  display.print(buf);
}

// held: 0 = idle, 1 = being held (pink), 2 = assigned (green)
FLASHMEM void draw_assign_button(uint8_t held = 0) {
  const uint8_t n = synth_drums_missed_count();
  char note[8] = "--";
  if (n) note_name(synth_drums_missed_note(cand < n ? cand : 0), note);
  TouchButton::drawButton(GRID.X[5], GRID.Y[5], "ASSIGN", note,
                          !n ? TouchButton::BUTTON_INACTIVE : held == 1 ? TouchButton::BUTTON_PINK
                          : held == 2 ? TouchButton::BUTTON_HIGHLIGHTED : TouchButton::BUTTON_NORMAL);
}

// The list changed (a note arrived, or one was assigned).
FLASHMEM void missed_changed() {
  const uint8_t n = synth_drums_missed_count();
  if (cand >= n) cand = 0;
  draw_row2();
  draw_assign_button();
}

// Activity lights: a key that was hit (from MIDI, the sequencer or its button) flashes green for about 100 ms.
FLASHMEM void update_activity() {
  const uint32_t now = millis();
  if (synth_drums_missed_version() != seen_missed_ver) {
    seen_missed_ver = synth_drums_missed_version();
    row2[0] = 0;                                  // a new note: the list is shown again
    missed_changed();
  }
  for (uint8_t k = 0; k < D::kKeys; k++) {
    const uint8_t c = synth_drums().hitCount(k);
    if (c != seen_hits[k]) {
      seen_hits[k] = c;
      lit_until[k] = now + 100;
      draw_key_button(k);
    } else if (lit_until[k] && (int32_t)(now - lit_until[k]) >= 0) {
      lit_until[k] = 0;
      draw_key_button(k);
    }
  }
}

// Lays the page out for the current key and model. A soft build keeps the screen and draws the editors over what is
// there (no flicker); a full build (page start, back from the name editor)
// clears everything. The selection and the edit state are kept either way, so this can run while a value is being
// edited (the model row rebuilds the page under the user's hand).
FLASHMEM void build(bool full) {
  const uint8_t old_knobs = knobs;
  knobs = D::knobCount(synth_drums().model(key));
  built_sk = D::sampleKnob(synth_drums().model(key));
  if (full) {
    ui.clear();
  } else {
    ui.clear_noisemaker();                      // forgets the editors only; they are drawn over what is there
    // Every row is drawn padded to its full width, so nothing needs wiping, except the knob rows a shorter model no
    // longer has (left column, rows 4..11; a text row is 10 pixels high).
    if (knobs < old_knobs) display.fillRect(0, 40, 178, 80, COLOR_BACKGROUND);
  }
  ui.setCursor(1, 1);
  ui.printLn("SYNTH DRUMS");

  // top row: kit, save, name, back to the performance's kit
  ui.setCursor(kKitCol, 1);
  ui.addCustomEditor("KIT", 0, 99, NULL, kit_get, kit_set, kit_render);
  ui.setCursor(kSaveCol, 1);
  ui.addCustomEditor("SAVE", 0, 99, NULL, save_get, save_set, save_render);
  ui.setCursor(kNameCol, 1);
  ui.addCustomEditor("NAME", 0, 1, NULL, action_get, action_set, name_render);
  ui.setCursor(kPerfCol, 1);
  ui.addCustomEditor("PERF", 0, 1, NULL, action_get, action_set, perf_render);

  // the key's model and note
  ui.setCursor(1, 3);                            // (row 2 stays empty under the top row)
  ui.addCustomEditor("MODEL", 0, D::kModels - 1, NULL, model_get, model_set, model_render);
  ui.setCursor(30, 3);                           // (the same column as the key settings below)
  ui.addCustomEditor("NOTE", 0, 127, NULL, note_get, note_set, note_render);

  // left column: the model's knobs (rows 4..11)
  ui.setCursor(1, 4);
  for (uint8_t k = 0; k < knobs; k++) {
    if ((int8_t)k == built_sk)
      ui.addCustomEditor("SAMPLE", 0, NUM_DRUMSET_CONFIG - 1, NULL, sample_get, sample_set, sample_render);
    else
      ui.addCustomEditor("K", 0, 127, NULL, knob_get, knob_set, knob_render);
  }

  // right column: the key's own settings (rows 4..11)
  ui.setCursor(30, 4);
  ui.addCustomEditor("VOLUME", 0, 127, NULL, param_get, param_set, param_render);
  ui.addCustomEditor("PAN", 0, 127, NULL, param_get, param_set, param_render);
  ui.addCustomEditor("PLAY MODE", 0, 5, NULL, param_get, param_set, param_render);
  ui.addCustomEditor("DRIVE", 0, 127, NULL, param_get, param_set, param_render);
  ui.addCustomEditor("RANDOM", 0, 127, NULL, param_get, param_set, param_render);
  ui.addCustomEditor("REVERB SEND", 0, 127, NULL, param_get, param_set, param_render);
  ui.addCustomEditor("DELAY 1 SEND", 0, 127, NULL, param_get, param_set, param_render);
  ui.addCustomEditor("DELAY 2 SEND", 0, 127, NULL, param_get, param_set, param_render);
  // the key's filter: rows 12..15 of the left column, under the knobs
  ui.setCursor(1, 12);
  ui.addCustomEditor("CUTOFF", 0, 127, NULL, param_get, param_set, param_render);
  ui.addCustomEditor("RESONANCE", 0, 127, NULL, param_get, param_set, param_render);
  ui.addCustomEditor("FILTER ENV", 0, 127, NULL, param_get, param_set, param_render);
  ui.addCustomEditor("FILTER TYPE", 0, 3, NULL, param_get, param_set, param_render);

  // the key's envelope: rows 12..15 of the right column (added after the filter: that is the encoder order)
  ui.setCursor(30, 12);
  ui.addCustomEditor("ATTACK", 0, 127, NULL, param_get, param_set, param_render);
  ui.addCustomEditor("HOLD", 0, 127, NULL, param_get, param_set, param_render);
  ui.addCustomEditor("DECAY", 0, 127, NULL, param_get, param_set, param_render);
  ui.addCustomEditor("LAG", 0, 127, NULL, param_get, param_set, param_render);

  if (generic_temp_select_menu >= ui.editorCount())      // the page may have got shorter
    generic_temp_select_menu = ui.editorCount() - 1;
  draw_key_buttons();
  draw_row2();
  draw_assign_button();
}

// Start editing a top-row slot from a tap: the same state as an encoder click on it.
FLASHMEM void enter_edit(uint8_t id) {
  generic_temp_select_menu = id;
  global_edit_state = 1;
  msg[0] = 0;
  if (id == ID_SAVE) save_slot = 0;
  ui.draw_editors(false);
}

// Touch. A touch handler is called by the main loop right after every touch read (about every 10 ms), so a short tap
// is not missed; the page's loop section only runs on encoder events, so everything is done right here. One action
// per touch: own edge detection, and the position is checked directly (TouchButton::isInArea), not through the
// shared flag of TouchButton::isPressed.
FLASHMEM void touch_handler() {
  static bool wasKey[D::kKeys] = {};
  static bool wasKit = false, wasSave = false, wasName = false, wasPerf = false;

  // the key buttons: play the key and switch to its page
  for (uint8_t k = 0; k < D::kKeys; k++) {
    int x, y;
    key_button_pos(k, x, y);
    const bool down = TouchButton::isInArea(x, y, TouchButton::BUTTON_SIZE_X, TouchButton::BUTTON_SIZE_Y);
    if (down && !wasKey[k]) {
#ifdef SYNTH_DRUMS_DEBUG
      LOG.printf("synth drums page: key %u\n", (unsigned)k);
#endif
      synth_drums().noteOn(k, 100);
      if (k != key) {
        // Leave edit mode (so the next click can't change the wrong value) and keep the focus on the same row: the
        // top row, MODEL, NOTE and the key settings are the same for every key; a knob keeps its position (or the
        // last knob, if the new model has fewer), as its meaning depends on the model.
        const uint8_t sel = generic_temp_select_menu;
        const uint8_t newKnobs = D::knobCount(synth_drums().model(k));
        uint8_t newSel = sel;
        if (sel >= kFirstKnob + knobs) newSel = kFirstKnob + newKnobs + (sel - (kFirstKnob + knobs));   // a key setting
        else if (sel >= kFirstKnob) newSel = kFirstKnob + (sel - kFirstKnob < newKnobs ? sel - kFirstKnob : newKnobs - 1);
        global_edit_state = 0;
        generic_temp_select_menu = newSel;
        key = k;
        msg[0] = 0;
        build();                                  // knobs, names and values are the new key's
      }
    }
    wasKey[k] = down;
  }

  // ASSIGN: a tap shows the next missed note, holding it for 2 seconds sets that note on the selected key
  {
    static bool wasAssign = false, fired = false;
    static uint32_t downAt = 0;
    const uint8_t n = synth_drums_missed_count();
    const bool down = n > 0 && TouchButton::isInArea(GRID.X[5], GRID.Y[5], TouchButton::BUTTON_SIZE_X, TouchButton::BUTTON_SIZE_Y);
    const uint32_t now = millis();
    if (down && !wasAssign) {
      downAt = now;
      fired = false;
      draw_assign_button(1);                      // pink: keep holding
    } else if (down && !fired && now - downAt >= 2000) {
      fired = true;
      const uint8_t note = synth_drums_missed_note(cand < n ? cand : 0);
      const uint8_t was = synth_drums().note(key);
      synth_drums().setNote(key, note);
      synth_drums_missed_remove(note);
      seen_missed_ver = synth_drums_missed_version();
      char a[8], b[8];
      note_name(note, a);
      note_name(was, b);
      snprintf(row2, sizeof row2, "%s -> KEY %u (WAS %s)", a, (unsigned)(key + 1), b);
      if (cand >= synth_drums_missed_count()) cand = 0;
      draw_key_buttons();                         // the key's button shows its new note
      ui.draw_editors(false);                     // and so does the NOTE row
      draw_row2();
      draw_assign_button(2);                      // green: done
    } else if (!down && wasAssign && !fired) {
      if (synth_drums_missed_count() > 1) cand = (cand + 1) % synth_drums_missed_count();   // a tap: the next note
      row2[0] = 0;
      draw_row2();
      draw_assign_button();
    } else if (!down && wasAssign && fired) {
      draw_assign_button();                       // released after an assignment
    }
    wasAssign = down;
  }

  update_activity();

  // the top row
  const bool kit = TouchButton::isInArea(kKitCol * 6, kTopY, 88, kTopH);
  const bool save = TouchButton::isInArea(kSaveCol * 6 - 4, kTopY, 50, kTopH);
  const bool name = TouchButton::isInArea(kNameCol * 6 - 2, kTopY, 36, kTopH);
  const bool perf = TouchButton::isInArea(kPerfCol * 6 - 2, kTopY, 40, kTopH);
  const bool k1 = kit && !wasKit, s1 = save && !wasSave, n1 = name && !wasName, p1 = perf && !wasPerf;
  wasKit = kit; wasSave = save; wasName = name; wasPerf = perf;
  if (k1) enter_edit(ID_KIT);
  else if (s1) enter_edit(ID_SAVE);
  else if (n1) do_action(A_NAME);
  else if (p1) do_action(A_PERF);
}

// ---- naming, loading, saving, going back ----

FLASHMEM void start_naming() {
  unregisterTouchHandler();
  registerTouchHandler(handle_generic_virtual_typewriter_touch);
  naming = true;
  display.fillScreen(COLOR_BACKGROUND);
  display.setTextSize(2);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  setCursor_textGrid(1, 1);
  display.print(F("KIT NAME"));
  strlcpy(edit_string_global, synth_drums_kit_name, sizeof edit_string_global);
  setCursor_textGrid(1, 2);
  display.print(F("[          ]    "));
  UI_select_name(2, 2, SYNTH_DRUMS_NAME_LEN, true);
  virtual_typewriter_init(0);
  virtual_typewriter_active = true;
}

FLASHMEM void finish_naming() {
  naming = false;
  virtual_typewriter_active = false;
  strlcpy(synth_drums_kit_name, edit_string_global, sizeof synth_drums_kit_name);
  unregisterTouchHandler();
  registerTouchHandler(touch_handler);
  ui.reset();
  build(true);
}

// Back to the performance's own kit.
FLASHMEM void go_back_to_performance() {
  if (synth_drums_has_stash()) synth_drums_restore_kit();                 // the tag shows "00 ..." again
  else if (synth_drums_kit_source != SYNTH_DRUMS_FROM_PERFORMANCE) set_msg("NO PERF KIT");   // (loaded with the performance, or saved over)
  preset = 0;
}

FLASHMEM void do_action(uint8_t what) {
  if (naming) return;
  global_edit_state = 0;
  if (what == A_NAME) {
    start_naming();
    return;
  }
  if (what == A_PERF) {
    go_back_to_performance();
    build();
    return;
  }
  if (what == A_LOAD) {
    msg[0] = 0;
    if (preset == 0) {
      go_back_to_performance();
    } else {
      const bool stashed = !synth_drums_has_stash() && synth_drums_kit_source == SYNTH_DRUMS_FROM_PERFORMANCE;
      if (stashed) synth_drums_stash_kit();         // keep the performance's kit so PERF can bring it back
      if (!load_sd_synth_drums_preset(preset)) {
        if (stashed) synth_drums_drop_stash();
        set_msg("EMPTY SLOT");
        preset = synth_drums_kit_source == SYNTH_DRUMS_FROM_PERFORMANCE ? 0 : synth_drums_kit_source;
      }
    }
    build();                                        // the whole kit changed: model, notes, name, tag
    return;
  }
  // A_SAVE into save_slot (0 = cancel)
  msg[0] = 0;
  if (save_slot == 0) {
    set_msg("CANCELLED");
  } else {
    if (!synth_drums_kit_name[0]) snprintf(synth_drums_kit_name, sizeof synth_drums_kit_name, "KIT %02u", (unsigned)save_slot);
    if (save_sd_synth_drums_preset(save_slot)) {
      set_msg("SAVED");
      preset = save_slot;                           // the kit is now this global preset's copy
    } else {
      set_msg("SAVE FAILED");
    }
    forget_slot();
  }
  save_slot = 0;
  build();
}

}  // namespace synth_page

FLASHMEM void UI_func_synth_drums(uint8_t param)
{
  using namespace synth_page;
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    for (uint8_t k = 0; k < D::kKeys; k++) { seen_hits[k] = synth_drums().hitCount(k); lit_until[k] = 0; }
    synth_drums_missed_clear();                   // only fresh misses are listed
    seen_missed_ver = synth_drums_missed_version();
    cand = 0;
    row2[0] = 0;
    registerTouchHandler(touch_handler);
    naming = false;
    msg[0] = 0;
    save_slot = 0;
    preset = synth_drums_kit_source == SYNTH_DRUMS_FROM_PERFORMANCE ? 0 : synth_drums_kit_source;
    forget_slot();
    ui.reset();
    build(true);
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    if (naming) {
      // the kit-name editor, as on the performance-name page
      display.setTextSize(2);
      const EncoderEvents e = getEncoderEvents(ENC_R);
      if (e.turned || e.pressed) {
        const bool done = UI_select_name(2, 2, SYNTH_DRUMS_NAME_LEN, false);
        if (e.pressed && done) finish_naming();
      }
    } else {
      // The framework turns a click into "edit mode on/off". On the top row that is the action: a click on NAME or
      // PERF does it at once; KIT and SAVE let you browse slots while editing and act when the edit is left.
      const bool wasEditing = global_edit_state == 1;
      const uint8_t sel = generic_temp_select_menu;
      ui.handle_input();
      const bool nowEditing = global_edit_state == 1;
      if (msg[0] && (sel != generic_temp_select_menu || wasEditing != nowEditing)) {
        msg[0] = 0;                                 // the message was for the last action only
        ui.draw_editors(false);
      }
      if (!wasEditing && nowEditing) {
        if (sel == ID_NAME) do_action(A_NAME);
        else if (sel == ID_PERF) do_action(A_PERF);
        else if (sel == ID_SAVE) { save_slot = 0; ui.draw_editors(false); }   // the kit field previews the slot
      } else if (wasEditing && !nowEditing) {
        if (sel == ID_KIT) do_action(A_LOAD);
        else if (sel == ID_SAVE) do_action(A_SAVE);
        else if (sel == ID_NAME || sel == ID_PERF) {}
      }
    }
  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    unregisterTouchHandler();
    virtual_typewriter_active = false;
    global_edit_state = 0;
    ui.clear();
  }
}
