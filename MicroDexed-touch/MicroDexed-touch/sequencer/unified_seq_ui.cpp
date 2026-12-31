// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_ui.cpp : the page, its status bar, tabs, focus and touch
//                       handling, drawing helpers and the list component
// ============================================================================
#include "config.h"
#include "sequencer/unified_sequencer.h"
#include "LCDMenuLib2.h"

#if defined ESP_DISPLAY
#include "esp32.h"
extern espdisplay display;
#elif defined RA_DISPLAY
#include "display/RA8875.h"
extern RA8875 display;
#else
#include "display/ILI9341_t3n.h"
extern ILI9341_t3n display;
#endif

extern LCDMenuLib2 LCDML;
extern bool global_edit_state;

#include "sequencer/unified_seq_ui.h"
#include "engines.h"
#include <math.h>
#include <ctype.h>
#if defined APC
#include "apc.h"
#endif

#include "sequencer/unified_seq_output.h"
#include "sequencer/unified_seq_record.h"
#include "sequencer/unified_seq_input.h"
#include "UI.h"          // ENC_L / ENC_R, get_drum_name_from_note
#include "drums.h"
#include "synth_drums/synth_drums.h"
#include "synth_drums/synth_drums_glue.h"
#include "touch.h"
#include <stdarg.h>
#include <stdio.h>

extern ts_t ts;
extern int  numTouchPoints;
extern drum_config_t drum_config[NUM_DRUMSET_CONFIG];
extern void checkWebRemote(void);
extern const EncoderEvents getEncoderEvents(uint8_t id);
extern void registerTouchHandler(TouchFn touchFn);
extern void unregisterTouchHandler(void);

using namespace UseqLayout;

UseqSelection useqSel;

// ---------------------------------------------------------------------------
//  Drawing helpers
// ---------------------------------------------------------------------------
// The TFT driver draws 1 px wide / high rectangles with a stale color
// (green lines at button edges, colored dots in the piano roll; the web
// remote shows them correctly). Those are drawn as lines, like the rest of
// the firmware does.
// ESP32 display: it draws everything at 2 x scale, but a line only 1 physical
// px wide, so a 1 px strip drawn as a line leaves a black line beside it (e.g.
// between the stacked fields of a two-line button). fillRect is scaled in
// both directions and has no stale color there, so the ESP32 always fills.
USEQ_FLASHMEM void ug_fill(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) {
  if (w <= 0 || h <= 0) return;
  checkWebRemote();
#if defined ESP_DISPLAY
  display.fillRect(x, y, w, h, c);
#else
  if (w == 1) display.drawLine(x, y, x, y + h - 1, c);
  else if (h == 1) display.drawLine(x, y, x + w - 1, y, c);
  else display.fillRect(x, y, w, h, c);
#endif
}

USEQ_FLASHMEM void ug_circle(int16_t x, int16_t y, int16_t r, uint16_t c) {
  checkWebRemote();
  display.fillCircle(x, y, r, c);
}

USEQ_FLASHMEM void ug_frame(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) {
  if (w <= 0 || h <= 0) return;
  ug_fill(x, y, w, 1, c);                  // as lines, see ug_fill
  ug_fill(x, y + h - 1, w, 1, c);
  ug_fill(x, y, 1, h, c);
  ug_fill(x + w - 1, y, 1, h, c);
}

USEQ_FLASHMEM void ug_hline(int16_t x, int16_t y, int16_t w, uint16_t c) { ug_fill(x, y, w, 1, c); }
USEQ_FLASHMEM void ug_vline(int16_t x, int16_t y, int16_t h, uint16_t c) { ug_fill(x, y, 1, h, c); }

USEQ_FLASHMEM void ug_text(int16_t x, int16_t y, const char* s, uint16_t fg, uint16_t bg) {
  display.setTextSize(1);
  display.setTextColor(fg, bg);
  display.setCursor(x, y);
  display.print(s);
}

USEQ_FLASHMEM void ug_textf(int16_t x, int16_t y, uint16_t fg, uint16_t bg, const char* fmt, ...) {
  char buf[64];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  ug_text(x, y, buf, fg, bg);
}

USEQ_FLASHMEM void ug_text2(int16_t x, int16_t y, const char* s, uint16_t fg, uint16_t bg) {
  display.setTextSize(2);
  display.setTextColor(fg, bg);
  display.setCursor(x, y);
  display.print(s);
  display.setTextSize(1);
}

USEQ_FLASHMEM void ug_box(int16_t x, int16_t y, int16_t w, int16_t h, const char* label, uint16_t fg, uint16_t bg) {
  ug_fill(x, y, w, h, bg);
  const int16_t tw = (int16_t)strlen(label) * CW;
  ug_text(x + (w - tw) / 2, y + (h - CH) / 2, label, fg, bg);
}

USEQ_FLASHMEM uint32_t useq_hash(const char* s, uint32_t h) {
  while (*s) { h ^= (uint8_t)*s++; h *= 16777619UL; }
  return h;
}

USEQ_FLASHMEM uint32_t useq_hash_u32(uint32_t h, uint32_t v) {
  for (uint8_t i = 0; i < 4; i++) { h ^= (v >> (i * 8)) & 0xFF; h *= 16777619UL; }
  return h;
}

USEQ_FLASHMEM void ug_field(UseqDrawCache& c, uint16_t idx, int16_t x, int16_t y, int16_t w, int16_t h,
  const char* text, int16_t tdx, int16_t tdy, uint16_t fg, uint16_t bg) {
  // clip the text to the field
  char t[54];
  int16_t maxChars = (w - tdx) / CW;
  if (maxChars < 0) maxChars = 0;
  if (maxChars > 53) maxChars = 53;
  uint8_t n = 0;
  while (text[n] && n < maxChars) { t[n] = text[n]; n++; }
  t[n] = 0;
  if (tdy + CH > h) tdy = (h > CH) ? h - CH : 0;

  uint32_t k = useq_hash_u32(2166136261UL, ((uint32_t)fg << 16) | bg);
  k = useq_hash_u32(k, ((uint32_t)(uint16_t)x << 16) | (uint16_t)y);
  k = useq_hash_u32(k, ((uint32_t)(uint16_t)w << 16) | (uint16_t)h);
  k = useq_hash_u32(k, ((uint32_t)(uint16_t)tdx << 16) | (uint16_t)tdy);
  k = useq_hash(t, k);
  if (!c.changed(idx, k)) return;

  const int16_t tw = (int16_t)n * CW;
  const int16_t th = (n && h >= CH) ? CH : 0;
  if (n) ug_text(x + tdx, y + tdy, t, fg, bg);   // glyphs with their background
  // then only the space around the text
  if (th) {
    ug_fill(x, y, w, tdy, bg);
    ug_fill(x, y + tdy + th, w, h - tdy - th, bg);
    ug_fill(x, y + tdy, tdx, th, bg);
    ug_fill(x + tdx + tw, y + tdy, w - tdx - tw, th, bg);
  }
  else {
    ug_fill(x, y, w, h, bg);
  }
}

USEQ_FLASHMEM void ug_field_c(UseqDrawCache& c, uint16_t idx, int16_t x, int16_t y, int16_t w, int16_t h,
  const char* text, uint16_t fg, uint16_t bg) {
  int16_t tw = (int16_t)strlen(text) * CW;
  if (tw > w) tw = w;
  ug_field(c, idx, x, y, w, h, text, (w - tw) / 2, (h - CH) / 2, fg, bg);
}

// ---- MIDI activity -------------------------------------------------------
static uint8_t  s_onSeen[USEQ_NUM_TRACKS];
static uint32_t s_shotUntil[USEQ_NUM_TRACKS];   // one-shot drums
static uint8_t  s_shotLayers[USEQ_NUM_TRACKS];
static uint8_t  s_pulse[USEQ_NUM_TRACKS];       // note-on seen in this refresh (very short notes)

USEQ_FLASHMEM static void useq_activity_service() {
  const uint32_t now = millis();
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) {
    s_pulse[t] = 0;
    const uint8_t on = useqEngine.noteOnCount(t);
    if (on == s_onSeen[t]) continue;                 // only note-ons count
    s_onSeen[t] = on;
    const uint8_t bit = (uint8_t)(1 << useqEngine.lastLayer(t));
    if (useqEngine.lastWasOneShot(t)) {
      s_shotUntil[t] = now + 100;
      s_shotLayers[t] = bit;
    }
    else {
      s_pulse[t] = bit;
    }
  }
}

USEQ_FLASHMEM uint8_t useq_ui_active_layers(uint8_t t) {
  if (t >= USEQ_NUM_TRACKS) return 0;
  uint8_t m = useqEngine.heldLayers(t) | s_pulse[t];
  if ((int32_t)(s_shotUntil[t] - millis()) > 0) m |= s_shotLayers[t];
  return m;
}

USEQ_FLASHMEM bool useq_ui_track_active(uint8_t t) { return useq_ui_active_layers(t) != 0; }

USEQ_FLASHMEM uint8_t useq_ui_layer_notes(uint8_t t, uint8_t layer) {
  if (t >= USEQ_NUM_TRACKS || layer >= USEQ_NUM_LAYERS) return 0;
  uint8_t n = useqEngine.heldCount(t, layer);
  const uint8_t bit = (uint8_t)(1 << layer);
  if (!n && (((int32_t)(s_shotUntil[t] - millis()) > 0 && (s_shotLayers[t] & bit)) || (s_pulse[t] & bit))) n = 1;
  return n;
}

USEQ_FLASHMEM uint8_t useq_ui_note_on_count(uint8_t t) { return t < USEQ_NUM_TRACKS ? s_onSeen[t] : 0; }

USEQ_FLASHMEM uint32_t useq_ui_active_mask() {
  uint32_t m = 0;
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) if (useq_ui_track_active(t)) m |= (1UL << t);
  return m;
}

static uint8_t s_lastSongTrack = 0, s_lastLiveTrack = USEQ_LIVE_FIRST;
USEQ_FLASHMEM void useq_ui_enter_part(bool live) {
  const uint8_t t = useqSel.track;
  if (live) {
    if (useq_is_live_track(t)) { s_lastLiveTrack = t; return; }
    s_lastSongTrack = t;
    useqSel.track = s_lastLiveTrack;
  }
  else {
    if (!useq_is_live_track(t)) { s_lastSongTrack = t; return; }
    s_lastLiveTrack = t;
    useqSel.track = s_lastSongTrack;
  }
}

USEQ_FLASHMEM void useq_ui_last_note_label(uint8_t t, char* out) {
  const uint8_t n = useqEngine.lastNote(t), d = useqEngine.lastDest(t);
  if (d == USEQ_INS_DRUM) {
    const char* name = useq_drum_name(n);
    uint8_t k = 0;
    if (name) for (; k < 3 && name[k]; k++) out[k] = name[k];
    out[k] = 0;
    if (!k) ug_note_name(n, out);
  }
  else {
    ug_note_name(n, out);
  }
}

USEQ_FLASHMEM void ug_note_name(uint8_t note, char* out) {
  static const char names[12][3] = { "C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-" };
  if (note > 127) { strcpy(out, PSTR("---")); return; }
  const int8_t oct = (int8_t)(note / 12) - 1;
  if (oct < 0) snprintf(out, 4, PSTR("%c%c%c"), names[note % 12][0], names[note % 12][1], 'm');
  else snprintf(out, 4, PSTR("%s%d"), names[note % 12], oct > 9 ? 9 : oct);
}

USEQ_FLASHMEM const char* useq_instrument_name(uint8_t ins) {
  if (useq_ins_is_vsc(ins)) return engine_vsc_name((uint8_t)useq_ins_vsc(ins), false);   // upstream's (engines.h)
  const int8_t e = engine_by_useq_any(ins);   // the engine table (engines.h)
  return e >= 0 ? engine_get(e)->name : PSTR("?");
}

USEQ_FLASHMEM const char* useq_device_name(uint8_t dev) {
  static const char* const n[] = { "INTERNAL", "USB HOST", "MIDI DIN", "USB DEVICE", "CV OUT" };
  return dev <= USEQ_DEV_CV ? n[dev] : "?";
}

USEQ_FLASHMEM const char* useq_quantize_name(uint8_t q) {
  static const char* const n[USEQ_Q_COUNT] = { "OFF", "1/64", "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4", "1/128" };
  return q < USEQ_Q_COUNT ? n[q] : "?";
}

USEQ_FLASHMEM const char* useq_arp_mode_name(uint8_t m) {
  static const char* const n[USEQ_ARP_COUNT] = { "UP", "DOWN", "UP/DOWN", "UP/DOWN+", "DOWN/UP", "DOWN/UP+", "RANDOM", "CHORD" };
  return m < USEQ_ARP_COUNT ? n[m] : "?";
}

USEQ_FLASHMEM void useq_dest_name(uint8_t dest, char* out) {
  if (dest >= USEQ_DEST_USB_BASE && dest < USEQ_DEST_USB_BASE + 16) sprintf(out, PSTR("USB %u"), dest - USEQ_DEST_USB_BASE + 1);
  else if (dest >= USEQ_DEST_DIN_BASE && dest < USEQ_DEST_DIN_BASE + 16) sprintf(out, PSTR("DIN %u"), dest - USEQ_DEST_DIN_BASE + 1);
  else if (dest >= USEQ_DEST_INT_BASE && dest < USEQ_DEST_INT_BASE + 16) sprintf(out, PSTR("INT %u"), dest - USEQ_DEST_INT_BASE + 1);
  else if (dest == USEQ_DEST_CV) strcpy(out, PSTR("CV"));
  else {
    strncpy(out, useq_instrument_name(dest), 8);
    out[8] = 0;
  }
}

// ---------------------------------------------------------------------------
//  Drums and audition
// ---------------------------------------------------------------------------
USEQ_FLASHMEM const char* useq_drum_name(uint8_t note) {
  const char* n = get_drum_name_from_note(note);
  return n ? n : "";
}

USEQ_FLASHMEM void ug_piano_key_row(int16_t y, int16_t w, int16_t rh, uint8_t p, bool cur, uint16_t curC) {
  static const bool black[12] = { 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0 };
  const int16_t kw = w - 1;
  const int16_t blackW = (int16_t)(kw * 6 / 15);              // black keys: 6 of the 15 px
  const uint8_t pc = p % 12;
  // white key area of this row (the cursor row's white part is colored)
  ug_fill(0, y, kw, rh, (cur && !black[pc]) ? curC : GREY1);
  // white key borders: the octave's 7 keys share its 12 rows equally
  const int16_t octBottom = y + rh + pc * rh;                 // lower edge of this octave's C
  for (uint8_t k = 0; k <= 7; k++) {
    const int16_t ly = (int16_t)(octBottom - (k * 12 * rh + 3) / 7);
    if (ly >= y && ly < y + rh) ug_hline(0, ly, kw, GREY3);
  }
  ug_vline(kw, y, rh, COLOR_BACKGROUND);                      // gap to the grid
  if (black[pc]) {                                            // the black key on top
    ug_fill(0, y, blackW, rh - 1, cur ? curC : COLOR_BACKGROUND);
    ug_hline(0, y + rh - 1, blackW, GREY3);
  }
  if (pc == 0) {                                              // "C3" on the C key (no black key on its row)
    char b[4];
    snprintf(b, sizeof(b), PSTR("C%d"), (p / 12 - 1) % 10);
    ug_text(2, y + (rh - 8) / 2, b, cur ? COLOR_SYSTEXT : GREY3, cur ? curC : GREY1);
  }
}

USEQ_FLASHMEM const char* useq_pitched_name(uint8_t n) {
  return n <= 45 ? useq_drum_name((uint8_t)(210 + n)) : "";   // its drum set entry has midinote 210 + n
}

USEQ_FLASHMEM int16_t useq_sample_index(uint8_t key) {
  for (uint16_t i = 0; i < NUM_DRUMSET_CONFIG - 1; i++)
    if (drum_config[i].midinote == key && key != 0) return (int16_t)i;
  return -1;
}

USEQ_FLASHMEM int16_t useq_sample_step(int16_t index, int8_t d) {
  int16_t i = index < 0 ? (d > 0 ? -1 : (int16_t)(NUM_DRUMSET_CONFIG - 1)) : index;
  for (;;) {
    i += d > 0 ? 1 : -1;
    if (i < 0 || i >= (int16_t)(NUM_DRUMSET_CONFIG - 1)) return -1;
    const uint16_t m = drum_config[i].midinote;
    if (m != 0 && (m < 128 || (m >= 210 && m <= 255))) return i;
  }
}

USEQ_FLASHMEM uint8_t useq_sample_key(int16_t index) {
  return (index >= 0 && index < (int16_t)(NUM_DRUMSET_CONFIG - 1)) ? (uint8_t)drum_config[index].midinote : 0;
}

USEQ_FLASHMEM int16_t useq_pitched_next(int16_t n, int8_t d) {
  // the pitched sample numbers in use: midinote 210 + n of a drum set entry
  int16_t best = -1;
  for (uint16_t i = 0; i < NUM_DRUMSET_CONFIG - 1; i++) {
    const int16_t m = drum_config[i].midinote;
    if (m < 210) continue;
    const int16_t k = (int16_t)(m - 210);
    if (d > 0 ? (k > n && (best < 0 || k < best)) : (k < n && (best < 0 || k > best))) best = k;
  }
  return best;
}

USEQ_FLASHMEM char useq_drum_shortname(uint8_t note) {
  for (uint16_t i = 0; i < NUM_DRUMSET_CONFIG - 1; i++)
    if (drum_config[i].midinote == note) {
      const char c = drum_config[i].shortname[0];
      return (c > ' ' && c < 127) ? (char)toupper((unsigned char)c) : 0;
    }
  return 0;
}

USEQ_FLASHMEM uint8_t useq_drum_note_of_class(uint8_t drumClass, uint8_t fallback) {
  for (uint16_t i = 0; i < NUM_DRUMSET_CONFIG - 1; i++)
    if (drum_config[i].drum_class == drumClass) return drum_config[i].midinote;
  return fallback;
}

// 8-note chords on several notes of a step need more than 16 voices
// ---------------------------------------------------------------------------
//  Synth Drums kit (content type SDRUM)
// ---------------------------------------------------------------------------
// a key that plays the same note as an earlier key is not a sound of its own
USEQ_FLASHMEM static bool sdrumKeyListed(uint8_t k) {
  AudioSynthDrums& d = synth_drums();
  if (k >= AudioSynthDrums::kKeys) return false;
  const uint8_t n = d.note(k);
  if (n > 127) return false;
  for (uint8_t j = 0; j < k; j++) if (d.note(j) == n) return false;
  return true;
}

USEQ_FLASHMEM int16_t useq_sdrum_index(uint8_t note) {
  AudioSynthDrums& d = synth_drums();
  for (uint8_t k = 0; k < AudioSynthDrums::kKeys; k++)
    if (d.note(k) == note) return k;
  return -1;
}

USEQ_FLASHMEM bool useq_sdrum_valid(uint8_t note) { return useq_sdrum_index(note) >= 0; }

USEQ_FLASHMEM int16_t useq_sdrum_step(int16_t index, int8_t d) {
  int16_t k = index < 0 ? (d > 0 ? -1 : (int16_t)AudioSynthDrums::kKeys) : index;
  for (;;) {
    k += d > 0 ? 1 : -1;
    if (k < 0 || k >= (int16_t)AudioSynthDrums::kKeys) return -1;
    if (sdrumKeyListed((uint8_t)k)) return k;
  }
}

USEQ_FLASHMEM uint8_t useq_sdrum_note(int16_t index) {
  return (index >= 0 && index < (int16_t)AudioSynthDrums::kKeys) ? synth_drums().note((uint8_t)index) : 0;
}

USEQ_FLASHMEM uint8_t useq_sdrum_first_note() {
  const int16_t k = useq_sdrum_step(-1, 1);
  return k >= 0 ? useq_sdrum_note(k) : AudioSynthDrums::defaultNote(0);
}

USEQ_FLASHMEM uint8_t useq_sdrum_count() {
  uint8_t c = 0;
  for (uint8_t k = 0; k < AudioSynthDrums::kKeys; k++) if (sdrumKeyListed(k)) c++;
  return c;
}

// the two letters of a key: its default-kit name while it has the default
// model, else its model's
USEQ_FLASHMEM static void sdrumKeyAbbrev(uint8_t k, char* out) {
  // the default kit (loom_drumline.c DL_SOUND_NAME): kick snare hat open clap ltom htom conga shaker string fm
  static const char kKeyAbbr[AudioSynthDrums::kKeys][3] = { "BD", "SD", "CH", "OH", "CP", "LT", "HT", "CG", "SH", "ST", "FM" };
  static const uint8_t kKeyModel[AudioSynthDrums::kKeys] = { 0, 1, 2, 2, 3, 8, 8, 7, 4, 6, 9 };
  // the models in AudioSynthDrums order (synth_drums.cpp kModelId)
  static const char kModelAbbr[AudioSynthDrums::kModels][3] = {
    "BD", "SD", "HH", "CP", "SH", "TB", "ST", "CG", "TM", "FM",     // kick snare hat clap shaker tamb string conga tom fm
    "XB", "XS", "XH", "XC", "XT", "XR", "XF", "XN", "CL", "SO",     // x kick .. x noise, clang, sophie
    "9B", "9S", "9T", "9R", "9C", "SM", "9H", "9O", "RD", "CY" };   // 909 kick .. clap, sample, 909 hat open ride crash
  const uint8_t m = synth_drums().model(k);
  const char* a = (m == kKeyModel[k]) ? kKeyAbbr[k] : (m < AudioSynthDrums::kModels ? kModelAbbr[m] : PSTR("??"));
  out[0] = a[0]; out[1] = a[1]; out[2] = 0;
}

USEQ_FLASHMEM void useq_sdrum_short(uint8_t note, char* out) {
  const int16_t k = useq_sdrum_index(note);
  if (k < 0) { snprintf(out, 4, PSTR("?%u"), note % 100); return; }
  sdrumKeyAbbrev((uint8_t)k, out);
  // another listed key with the same letters: add the key number (1-9, A, B)
  for (uint8_t j = 0; j < AudioSynthDrums::kKeys; j++) {
    if (j == k || !sdrumKeyListed(j)) continue;
    char o[3];
    sdrumKeyAbbrev(j, o);
    if (o[0] == out[0] && o[1] == out[1]) {
      out[2] = (char)(k < 9 ? '1' + k : 'A' + (k - 9));
      out[3] = 0;
      return;
    }
  }
}

USEQ_FLASHMEM const char* useq_sdrum_name(uint8_t note) {
  static char b[32];
  const int16_t k = useq_sdrum_index(note);
  if (k < 0) { snprintf(b, sizeof(b), PSTR("NOT IN THE KIT (%u)"), note); return b; }
  char sh[4];
  useq_sdrum_short(note, sh);
  snprintf(b, sizeof(b), PSTR("KEY %d %s  %s"), k + 1, AudioSynthDrums::modelName(synth_drums().model((uint8_t)k)), sh);
  for (char* c = b; *c; c++) *c = (char)toupper((unsigned char)*c);
  return b;
}

struct PreviewVoice { uint8_t dest, note; uint32_t offAt; bool active; };
static PreviewVoice s_prev[32];

USEQ_FLASHMEM static void previewOn(uint8_t dest, int16_t note, uint8_t vel, uint16_t ms) {
  if (note < 0 || note > 127) return;
  UseqOutput* o = useq_firmware_output();
  for (auto& v : s_prev)                         // the same note again: restart it
    if (v.active && v.dest == dest && v.note == note) { o->noteOff(dest, (uint8_t)note); v.active = false; }
  o->noteOn(dest, (uint8_t)note, vel);
  if (useq_dest_is_drum(dest)) return;
  for (auto& v : s_prev) {
    if (!v.active) {
      v = { dest, (uint8_t)note, millis() + ms, true };
      return;
    }
  }
  o->noteOff(dest, (uint8_t)note);   // no room: keep it short
}

USEQ_FLASHMEM uint8_t useq_chord_voices(uint8_t track, uint8_t aux) {
  const uint8_t tv = useqStore.track(track).chordVoices;
  return (tv >= 1 && tv <= 8) ? tv : useq_chord_count(aux);
}

USEQ_FLASHMEM uint16_t useq_note_ms(const UseqNote& n, uint16_t fallback) {
  if (n.len == USEQ_LEN_LATCH) return fallback;
  float bpm = useq_get_bpm();
  if (bpm < 20.0f) bpm = 20.0f;
  uint32_t ms = (uint32_t)((float)n.len * 60000.0f / (bpm * (float)USEQ_PPQN));
  if (ms < 60) ms = 60;                          // audible
  if (ms > 1500) ms = 1500;                      // a long note is only previewed
  return (uint16_t)ms;
}

USEQ_FLASHMEM void useq_preview_with(const UseqPreviewSound& s, const UseqNote& n, uint16_t ms) {
  const UseqTrack& trk = useqStore.track(s.track);
  const uint8_t dest = s.dest;
  const bool drum = useq_dest_is_kit(dest);   // a kit: the note is the sound, never transposed
  uint8_t vel = n.vel ? n.vel : 100;
  const int16_t tr = drum ? 0 : (int16_t)trk.transpose + s.transpose;
  switch (n.kind()) {
  case USEQ_KIND_NOTE:
    previewOn(dest, (int16_t)n.note + tr, vel, ms);
    break;
  case USEQ_KIND_CHORD: {                        // the full chord, as the engine plays it
    if (trk.arp.velocity) vel = trk.arp.velocity;   // CHORD / ARP VEL
    const uint8_t type = useq_chord_type(n.aux) % USEQ_CHORD_COUNT;
    const uint8_t voices = useq_chord_voices(s.track, n.aux);
    for (uint8_t i = 0; i < voices; i++)
      previewOn(dest, (int16_t)n.note + tr + useq_chord_intervals[type][i], vel, ms);
    break;
  }
  case USEQ_KIND_PITCHED_DRUM:
    useq_firmware_output()->pitchedDrum(n.aux, n.note, vel);
    break;
  default:
    break;
  }
}

USEQ_FLASHMEM void useq_preview(uint8_t track, const UseqNote& n, uint16_t ms) {
  const UseqPreviewSound s{ track, useq_track_dest(useqStore.track(track)), 0 };
  useq_preview_with(s, n, ms);
}

USEQ_FLASHMEM void useq_preview_step(uint8_t track, uint8_t pattern, uint8_t step, uint8_t layerMask) {
  uint16_t first;
  const uint16_t cnt = useqStore.stepNotes(pattern, step, first);
  const UseqNote* n = useqStore.notes(pattern);
  for (uint16_t i = first; i < first + cnt; i++)
    if ((layerMask >> n[i].layer()) & 1) useq_preview(track, n[i]);
}

USEQ_FLASHMEM void useq_preview_stop() {
  for (auto& v : s_prev) {
    if (v.active) {
      useq_firmware_output()->noteOff(v.dest, v.note);
      v.active = false;
    }
  }
}

USEQ_FLASHMEM static void previewService() {
  const uint32_t now = millis();
  for (auto& v : s_prev) {
    if (v.active && (int32_t)(now - v.offAt) >= 0) {
      useq_firmware_output()->noteOff(v.dest, v.note);
      v.active = false;
    }
  }
}

// ---------------------------------------------------------------------------
//  Step preview setting (MORE: STEP PREVIEW), kept in sys.json
// ---------------------------------------------------------------------------
extern bool save_sd_sys_json(void);                  // dexed_sd.cpp

uint8_t useq_step_preview_mode = USEQ_STEP_PREVIEW_IDLE;   // sys.json overwrites it at boot
static uint32_t s_prefSaveAt = 0;                   // 0 = nothing to save

USEQ_FLASHMEM bool useq_step_preview_allowed() {
  if (useq_step_preview_mode == USEQ_STEP_PREVIEW_ALWAYS) return true;
  if (useq_step_preview_mode == USEQ_STEP_PREVIEW_IDLE) return !useq_running();
  return false;
}

USEQ_FLASHMEM void useq_step_preview_mode_changed() {
  if (useq_step_preview_mode >= USEQ_STEP_PREVIEW_COUNT) useq_step_preview_mode = USEQ_STEP_PREVIEW_IDLE;
  s_prefSaveAt = millis() + 1500;                    // after the last encoder step
  if (!s_prefSaveAt) s_prefSaveAt = 1;
}

USEQ_FLASHMEM static void prefSaveService(bool now) {
  if (!s_prefSaveAt) return;
  if (!now && (int32_t)(millis() - s_prefSaveAt) < 0) return;
  s_prefSaveAt = 0;
  save_sd_sys_json();
}

// ---------------------------------------------------------------------------
//  Shell state
// ---------------------------------------------------------------------------
static uint8_t  s_tab = USEQ_TAB_SONG;
static bool     s_tabsFocused = false;
static bool     s_needFull = true;
static char     s_msg[36] = { 0 };
static uint32_t s_msgUntil = 0;

static UseqTouch s_touch;
static bool      s_touchWasDown = false;
static uint32_t  s_touchDownAt = 0;
static uint32_t  s_lastRepeat = 0;
static uint8_t   s_touchZone = 0;     // 0 none, 1 status, 2 tabs, 3 content

// status bar cache
static struct {
  int8_t   running = -1;
  int16_t  bpm10 = -1;
  uint32_t pos = 0xFFFFFFFF;
  uint16_t sel = 0xFFFF;
  int16_t  voices = -1;
  bool     msg = false;
  int8_t   rec = -1;
} s_sc;

// the song track editor (TAPE1-4 of a LIVE track) shows in the PATT tab while
// it is open (useq_open_song_tape); leaving it gives the tab back to PATT
static bool s_songTapeEdit = false;
USEQ_FLASHMEM void useq_song_tape_closed() { s_songTapeEdit = false; }

USEQ_FLASHMEM UseqView* useq_view_for_tab(uint8_t tab) {
  switch (tab) {
  case USEQ_TAB_SONG:  return useq_song_view();
  case USEQ_TAB_CHAIN: return useq_chain_view();
  case USEQ_TAB_PATT:                         // the song track editor, or the pattern editor
    return (s_songTapeEdit || useqStore.track(useqSel.track).mode == USEQ_TRACK_TAPE) ? useq_tape_view() : useq_patt_view();
  case USEQ_TAB_LIVE:  return useq_live_view();
  case USEQ_TAB_TRACK: return useq_track_view();
  default:             return useq_more_view();
  }
}

USEQ_FLASHMEM static UseqView* view() { return useq_view_for_tab(s_tab); }

USEQ_FLASHMEM void useq_ui_message(const char* msg) {
  strncpy(s_msg, msg, sizeof(s_msg) - 1);
  s_msg[sizeof(s_msg) - 1] = 0;
  s_msgUntil = millis() + 2000;
  s_sc.voices = -2;        // force repaint of that field
}

USEQ_FLASHMEM void useq_ui_full_redraw() { s_needFull = true; }
USEQ_FLASHMEM bool useq_ui_content_focused() { return !s_tabsFocused; }

static void drawTabs();

void useq_tape_editor_set_tape(int8_t tape);    // unified_seq_ui_tape.cpp

// the editor of a LIVE track over the song (its older song recordings and
// the mutes of its layers), with this TAPE layer
USEQ_FLASHMEM static void openTapeEditor(int8_t tape, uint8_t layer) {
  if (!useq_is_live_track(useqSel.track)) useq_ui_enter_part(true);
  useq_tape_editor_set_layer(layer);
  if (s_tab == USEQ_TAB_PATT) {
    view()->leave();                              // (leaving ends a TAPE mode)
    useq_tape_editor_set_tape(tape);
    s_songTapeEdit = true;
    view()->enter();
    useq_ui_full_redraw();
    return;
  }
  useq_tape_editor_set_tape(tape);
  s_songTapeEdit = true;
  useq_ui_goto_tab(USEQ_TAB_PATT);
}
USEQ_FLASHMEM void useq_open_song_tape(uint8_t layer) { openTapeEditor(-1, layer); }
// TAPE1-4: the notes of the TAPE's own tape
USEQ_FLASHMEM void useq_open_tape_track(uint8_t tape) { openTapeEditor((int8_t)(tape & 3), tape & 3); }

USEQ_FLASHMEM void useq_ui_goto_tab(uint8_t tab) {
  if (tab >= USEQ_TAB_COUNT || tab == s_tab) return;
  view()->leave();
  s_tab = tab;
  s_tabsFocused = false;
  view()->enter();
  drawTabs();
  ug_fill(0, CONTENT_Y, W, CONTENT_H, COLOR_BACKGROUND);
  view()->draw(true);
  view()->dirty = false;
}

// ---------------------------------------------------------------------------
//  Recording into a track without chain: create pattern + chain first
// ---------------------------------------------------------------------------
// the longest pattern of the other tracks' chains in this row (0 = none)
USEQ_FLASHMEM static uint8_t rowPatternLength(uint8_t row, uint8_t except) {
  uint8_t mx = 0;
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) {
    if (t == except) continue;
    const uint8_t c = useqStore.songCell(row, t);
    if (c == USEQ_NONE) continue;
    for (uint8_t k = 0; k < useqStore.chainLength(c); k++) {
      const uint8_t p = useqStore.chain(c).slot[k].pattern;
      if (p != USEQ_NONE && useqStore.header(p).length > mx) mx = useqStore.header(p).length;
    }
  }
  return mx;
}

// first free pattern and chain, chain into the song row
USEQ_FLASHMEM static bool createRecPattern(uint8_t t, uint8_t row, uint8_t steps) {   // t: the selected track
  const uint8_t p = useqStore.findFreePattern();
  if (p == USEQ_NONE) { useq_ui_message(PSTR("NO FREE PATTERN")); return false; }
  const uint8_t c = useqStore.findFreeChain();
  if (c == USEQ_NONE) { useq_ui_message(PSTR("NO FREE CHAIN")); return false; }
  useqStore.setLength(p, steps);
  {
    const uint8_t dst = useq_track_dest(useqStore.track(t));
    useqStore.header(p).viewHint = dst == USEQ_INS_SYNTHDRUMS ? USEQ_VIEW_SDRUM
      : (useq_dest_is_drum(dst) ? USEQ_VIEW_DRUM : USEQ_VIEW_INST);
  }
  useqStore.touch(p);
  if (!useqStore.setChainSlot(c, 0, p) || !useqStore.setSongCell(row, t, c)) { useq_ui_message(PSTR("CREATE FAILED")); return false; }
  useqSel.pattern = p;
  useqSel.chain = c;
  char m[28];
  snprintf(m, sizeof(m), PSTR("NEW P%u C%u"), p, c);       // the selected track; fits the status bar
  useq_ui_message(m);
  return true;
}

USEQ_FLASHMEM static bool startNow(uint8_t row) {
  return useq_start(row, useqRecorder.armed() ? useqRecorder.cfg.countInBars : 0);
}

// Start the song at startRow. recRow is the row where a recording goes
// when REC is armed (a new pattern for an empty SONG cell): the cursor row,
// also when playback itself starts elsewhere (top PLAY: start of the song).
USEQ_FLASHMEM bool useq_ui_start_song_at(uint8_t recRow, uint8_t startRow) {
  const uint8_t t = useqSel.track;
  const uint8_t row = recRow;
  if (useqRecorder.armed() && useqStore.track(t).mode == USEQ_TRACK_LIVE &&
    useqStore.liveEnsurePattern(t) == USEQ_NONE) {      // LIVE: the live pattern, no dialog
    useq_ui_message(PSTR("NO FREE PATTERN"));
    return false;
  }
  if (useqRecorder.armed() && useqStore.track(t).mode == USEQ_TRACK_PATTERN && useqStore.songCell(row, t) == USEQ_NONE) {
    uint8_t len = rowPatternLength(row, t);               // the row's length, else the track's PATTERN LENGTH
    if (!len) len = useqStore.song().liveDefaultLen ? useqStore.song().liveDefaultLen : 16;
    if (!createRecPattern(t, row, len)) return false;
  }
  return startNow(startRow);
}

USEQ_FLASHMEM bool useq_ui_start_song(uint8_t row) { return useq_ui_start_song_at(row, row); }

// The start of the song: its first row with a chain that has patterns (rows
// above it are empty and would end the song). No such row: 0, the engine
// then plays the LIVE tracks and tapes on their own.
USEQ_FLASHMEM static uint8_t songStartRow() {
  for (uint16_t r = 0; r < USEQ_SONG_ROWS; r++)
    for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) {
      if (useqStore.track(t).mode != USEQ_TRACK_PATTERN) continue;
      const uint8_t c = useqStore.songCell((uint8_t)r, t);
      if (c != USEQ_NONE && useqStore.chainLength(c) > 0) return (uint8_t)r;
    }
  return 0;
}

static bool s_keepInput = false;
static bool s_pageOpen = false;      // the sequencer page is open
USEQ_FLASHMEM void useq_ui_keep_input_while_away() { s_keepInput = true; }

USEQ_FLASHMEM bool useq_ui_omni_input() {
  if (s_keepInput) return true;                         // an instrument page opened from LIVE
  if (!s_pageOpen) return false;                        // other pages: normal routing (zones still work)
  if (useqRecorder.armed()) return true;                // recording / step entry
  if (s_tab == USEQ_TAB_TRACK) return true;              // TRACK: hear the track (or TAPE) being set up
  return s_tab == USEQ_TAB_LIVE && useq_live_routes_input();
}

// TRACK tab open with TAPE1-4 selected: that TAPE (0..3), else -1
int8_t useq_track_view_tape();
USEQ_FLASHMEM int8_t useq_ui_track_tab_tape() {
  return (s_pageOpen && s_tab == USEQ_TAB_TRACK) ? useq_track_view_tape() : (int8_t)-1;
}

// The top PLAY (status bar), the hardware start buttons and MIDI start
// (not slave): always the whole song from its start, loop points or not
// (the loop applies once playback reaches the loop end). Where the cursor
// is only matters for a recording (REC armed): see useq_ui_start_song_at.
USEQ_FLASHMEM void useq_toggle_play(void) {
  if (useq_running()) useq_stop();
  else useq_ui_start_song_at(useqSel.row, songStartRow());
}

// ---------------------------------------------------------------------------
//  Status bar
// ---------------------------------------------------------------------------
// The status bar is aligned with the tab strip below it (tabX(i) = i * 321 / 6:
// tabs of 52 / 53 px with a 1 px gap, the last one ends at the right border 319).
// PLAY and REC end where the SONG and CHAIN tabs end; KEYS covers the MORE tab.
static constexpr int16_t SB_PLAY_X = 0, SB_PLAY_W = 52;
static constexpr int16_t SB_REC_X = 54, SB_REC_W = 52;
static constexpr int16_t SB_TXT_X = SB_REC_X + SB_REC_W + 4;
static constexpr int16_t SB_TXT_W = W - SB_TXT_X;
static constexpr int16_t SB_LINE1 = 3, SB_LINE2 = 13;
static constexpr int16_t SB_BPM_X = SB_TXT_X;
static constexpr int16_t SB_POS_X = SB_TXT_X + 42;
static constexpr int16_t SB_SEL_X = SB_TXT_X;
static constexpr int16_t SB_MSG_X = SB_TXT_X + 68;
static constexpr int16_t SB_KEYS_W = 53, SB_KEYS_X = W - SB_KEYS_W;   // KEYS (on-screen keyboard): above the MORE tab (267..319)

USEQ_FLASHMEM static void drawStatus(bool full) {
  const bool running = useq_running();
  if (full || s_sc.running != (int8_t)running) {
    s_sc.running = running;
    ug_box(SB_PLAY_X, 0, SB_PLAY_W, BUTTON_H, running ? PSTR("STOP") : PSTR("PLAY"),
      COLOR_SYSTEXT, running ? RED : MIDDLEGREEN);
  }
  if (full) {
    ug_fill(0, BUTTON_H, W, STATUS_H - BUTTON_H, COLOR_BACKGROUND);
  }
  const int8_t rec = !useqRecorder.armed() ? 0 : (useqEngine.inCountIn() ? 2 : 1);
  if (full || rec != s_sc.rec) {
    s_sc.rec = rec;
    ug_box(SB_REC_X, 0, SB_REC_W, BUTTON_H, rec == 2 ? PSTR("CNT") : PSTR("REC"),
      rec ? COLOR_SYSTEXT : GREY1, rec ? RED : GREY3);
  }

  const int16_t bpm10 = (int16_t)(useq_get_bpm() * 10.0f + 0.5f);
  if (full || bpm10 != s_sc.bpm10) {
    s_sc.bpm10 = bpm10;
    ug_textf(SB_BPM_X, SB_LINE1, COLOR_SYSTEXT, COLOR_BACKGROUND, PSTR("%3d.%d"), bpm10 / 10, bpm10 % 10);
  }

  const UseqTrack& seltrack = useqStore.track(useqSel.track);
  const UseqTrackPos tp = useqEngine.trackPos(useqSel.track);
  uint32_t pos;
  if (!running) pos = 0xFFFFFFFEu;
  else if (seltrack.mode == USEQ_TRACK_LIVE) {
    const uint8_t plen = (tp.pattern != USEQ_NONE) ? useqStore.header(tp.pattern).length : 0;
    pos = 0x80000000u | ((uint32_t)tp.pattern << 24) | ((uint32_t)tp.step << 12) | plen;
  }
  else if (seltrack.mode == USEQ_TRACK_TAPE) {
    uint8_t sg = 0, st = 0, tk = 0;
    if (!useqEngine.tapePosition(useqSel.track, sg, st, tk)) { sg = 0; st = 0; }
    pos = 0x40000000u | ((uint32_t)sg << 24) | ((uint32_t)st << 12) | 0u;
  }
  else {
    pos = ((uint32_t)useqEngine.row() << 24) | ((uint32_t)useqEngine.rowStep() << 12) | useqEngine.rowLength();
  }
  if (full || pos != s_sc.pos) {
    s_sc.pos = pos;
    char b[24];
    if (!running) snprintf(b, sizeof(b), PSTR("ROW %u STOP"), useqSel.row + 1);
    else if (seltrack.mode == USEQ_TRACK_LIVE) {
      const uint8_t plen = (tp.pattern != USEQ_NONE) ? useqStore.header(tp.pattern).length : 0;
      snprintf(b, sizeof(b), PSTR("LIVE P%u %u/%u"), tp.pattern, tp.step + 1, plen);
    }
    else if (seltrack.mode == USEQ_TRACK_TAPE) {
      uint8_t sg = 0, st = 0, tk = 0;
      if (!useqEngine.tapePosition(useqSel.track, sg, st, tk)) { sg = 0; st = 0; }
      snprintf(b, sizeof(b), PSTR("TAPE %u:%u"), sg + 1, st + 1);
    }
    else {
      snprintf(b, sizeof(b), PSTR("ROW %u %u/%u"), useqEngine.row() + 1, useqEngine.rowStep() + 1, useqEngine.rowLength());
    }
    ug_textf(SB_POS_X, SB_LINE1, running ? COLOR_SYSTEXT : GREY2, COLOR_BACKGROUND, PSTR("%-17.17s"), b);
  }

  // KEYS: only in views with an on-screen keyboard (PATT: TRK / ROLL)
  {
    static int8_t shownKb = -2;
    const int8_t kb = view()->keyboardState();
    if (full || kb != shownKb) {
      shownKb = kb;
      s_sc.voices = -2;                              // the message has another width
      if (kb < 0) ug_fill(SB_KEYS_X, 0, SB_KEYS_W, BUTTON_H, COLOR_BACKGROUND);
      else ug_box(SB_KEYS_X, 0, SB_KEYS_W, BUTTON_H, PSTR("KEYS"), kb ? COLOR_SYSTEXT : GREY1, kb ? RED : GREY3);
    }
  }

  const uint16_t sel = ((uint16_t)useqSel.track << 8) | useqSel.pattern;
  // a message takes the whole second line, up to the KEYS button or the border
  const bool msgActive = s_msg[0] && (int32_t)(s_msgUntil - millis()) > 0;
  const int16_t lineW = (view()->keyboardState() < 0 ? W : SB_KEYS_X - 1) - SB_SEL_X;
  if (!msgActive && s_sc.msg) {                       // it is over: the line as before
    ug_fill(SB_SEL_X, SB_LINE2, lineW, CH, COLOR_BACKGROUND);
    s_sc.sel = 0xFFFF;
  }
  if (!msgActive && (full || sel != s_sc.sel)) {
    s_sc.sel = sel;
    const bool live = useq_is_live_track(useqSel.track);   // L1-L12, as everywhere
    ug_textf(SB_SEL_X, SB_LINE2, GREY1, COLOR_BACKGROUND, PSTR("%c%u P%u   "), live ? 'L' : 'T',
      (unsigned)(live ? useqSel.track - USEQ_LIVE_FIRST : useqSel.track) + 1, useqSel.pattern);
  }
  if (msgActive) {
    if (full || !s_sc.msg || s_sc.voices == -2) {
      s_sc.msg = true;
      s_sc.voices = -1;
      const int n = lineW / CW;
      ug_textf(SB_SEL_X, SB_LINE2, COLOR_SYSTEXT, COLOR_BACKGROUND, PSTR("%-*.*s"), n, n, s_msg);
    }
  }
  else {
    if (s_msg[0]) s_msg[0] = 0;
    const int16_t v = useqEngine.activeVoices();
    if (full || s_sc.msg || v != s_sc.voices) {
      s_sc.msg = false;
      s_sc.voices = v;
      ug_textf(SB_MSG_X, SB_LINE2, GREY2, COLOR_BACKGROUND, PSTR("VOICES %-3d  "), v);
    }
  }
}

// ---------------------------------------------------------------------------
//  Tabs
// ---------------------------------------------------------------------------
// tab i starts at tabX(i); each tab ends 1 px before the next one starts. With
// (W + 1) the last tab ends exactly at the right border (319): 6 tabs of
// 52 / 53 px (320 - 5 gaps can not be split into 6 equal widths)
USEQ_FLASHMEM static int16_t tabX(uint8_t i) { return (int16_t)((int32_t)i * (W + 1) / USEQ_TAB_COUNT); }

USEQ_FLASHMEM static void drawTabs() {
  for (uint8_t i = 0; i < USEQ_TAB_COUNT; i++) {
    const int16_t x = tabX(i);
    const int16_t w = tabX(i + 1) - x - 1;
    const bool active = (i == s_tab);
    ug_box(x, TABS_Y, w, BUTTON_H, useq_view_for_tab(i)->label(),
      active ? COLOR_SYSTEXT : GREY1, active ? MIDDLEGREEN : GREY3);
    if (active && s_tabsFocused) {          // tab strip has the encoder focus
      ug_frame(x, TABS_Y, w, BUTTON_H, RED);
      ug_frame(x + 1, TABS_Y + 1, w - 2, BUTTON_H - 2, RED);
    }
  }
  ug_hline(0, TABS_Y + BUTTON_H, W, COLOR_BACKGROUND);
  // separator line below the tabs, removed (the cursor shows the focus):
  // ug_hline(0, TABS_Y + TABS_H - 1, W, s_tabsFocused ? GREY3 : MIDDLEGREEN);
}

USEQ_FLASHMEM static void switchTab(int8_t d) {
  int8_t t = (int8_t)s_tab + d;
  if (t < 0) t = USEQ_TAB_COUNT - 1;
  if (t >= USEQ_TAB_COUNT) t = 0;
  const bool keepFocus = s_tabsFocused;
  useq_ui_goto_tab((uint8_t)t);
  s_tabsFocused = keepFocus;
  drawTabs();
}

// ---------------------------------------------------------------------------
//  Touch
// ---------------------------------------------------------------------------
USEQ_FLASHMEM static void touchStatus(const UseqTouch& t) {
  if (!t.pressed) return;
  if (useq_hit(t, SB_PLAY_X, 0, SB_PLAY_W, STATUS_H)) {
    useq_toggle_play();
  }
  else if (useq_hit(t, SB_REC_X, 0, SB_REC_W, STATUS_H)) {
    useqRecorder.setArmed(!useqRecorder.armed());
    useq_ui_message(useqRecorder.armed() ? PSTR("REC ARMED") : PSTR("REC OFF"));
  }
  else if (useq_hit(t, SB_KEYS_X, 0, SB_KEYS_W, STATUS_H) && view()->keyboardState() >= 0) {
    view()->toggleKeyboard();
  }
  else if (useq_hit(t, SB_TXT_X, 0, SB_TXT_W, STATUS_H)) {
    useq_ui_goto_tab(USEQ_TAB_MORE);
  }
}

USEQ_FLASHMEM static void touchTabs(const UseqTouch& t) {
  if (!t.pressed) return;
  for (uint8_t i = 0; i < USEQ_TAB_COUNT; i++) {
    if (t.x >= tabX(i) && t.x < tabX(i + 1)) {
      s_tabsFocused = false;
      if (i != s_tab) useq_ui_goto_tab(i);
      else drawTabs();
      view()->focus();
      return;
    }
  }
}

USEQ_FLASHMEM static void useq_touch_handler() {
  const uint32_t now = millis();
  const bool down = numTouchPoints > 0;
  UseqTouch& t = s_touch;
  t.pressed = down && !s_touchWasDown;
  t.released = !down && s_touchWasDown;
  t.repeat = false;
  t.down = down;
  if (down) {
    t.x = ts.p.x;
    t.y = ts.p.y;
    if (t.pressed) {
      t.startX = t.x;
      t.startY = t.y;
      s_touchDownAt = now;
      s_lastRepeat = now;
      s_touchZone = (t.y < STATUS_H) ? 1 : (t.y < CONTENT_Y ? 2 : 3);
    }
    t.heldMs = now - s_touchDownAt;
    if (t.heldMs > 400 && now - s_lastRepeat >= 80) {
      t.repeat = true;
      s_lastRepeat = now;
    }
  }
  s_touchWasDown = down;
  if (!t.pressed && !t.released && !t.repeat && !(down && s_touchZone == 3)) return;

  switch (s_touchZone) {
  case 1: touchStatus(t); break;
  case 2: touchTabs(t); break;
  case 3:
    if (t.pressed && s_tabsFocused) {
      s_tabsFocused = false;
      drawTabs();
      view()->focus();
    }
    view()->touch(t);
    break;
  default: break;
  }
  if (t.released) s_touchZone = 0;
}

// ---------------------------------------------------------------------------
//  Page
// ---------------------------------------------------------------------------
USEQ_FLASHMEM static void fullRedraw() {
  display.fillScreen(COLOR_BACKGROUND);
  drawStatus(true);
  drawTabs();
  view()->draw(true);
  view()->dirty = false;
  s_needFull = false;
}

// open the page on a tab (main menu buttons, startup page)
static uint8_t s_openTab = 0xFF;
FLASHMEM void useq_open_page(uint8_t tab) {
  s_openTab = tab;
  if (page_is(UI_func_unified_sequencer)) {
    useq_ui_goto_tab(tab);
    s_openTab = 0xFF;
  }
  else
    LCDML.OTHER_jumpToFunc(UI_func_unified_sequencer);
}

void useq_live_select_mode(uint8_t mode, bool shown);   // unified_seq_ui_live.cpp

FLASHMEM void useq_open_live(uint8_t mode) {
  useq_live_select_mode(mode, s_pageOpen && s_tab == USEQ_TAB_LIVE);
  useq_open_page(USEQ_TAB_LIVE);
}

FLASHMEM uint8_t useq_page_tab(void) { return s_pageOpen ? s_tab : 0xFF; }

// ---------------------------------------------------------------------------
//  MAM boards: the two OLEDs above the encoders and the right LED ring
//  left OLED:  what a push of ENC L does (DONE / TABS / BACK)
//  right OLED: what is selected and its value (the view's hwInfo(), else the
//              tab and the selection); "> " while a value is edited
//  LED ring:   a value the view reports (hwInfo().ring), while it is edited
//              and for a moment after it changed
// ---------------------------------------------------------------------------
#define USEQ_HW_HOLD_MS 1500
static uint32_t s_hwHoldUntil = 0;
static int16_t  s_hwLastV = 0;
static uint32_t s_hwLastKey = 0;

// default: no own text (the shell shows the tab and the selection)
USEQ_FLASHMEM bool UseqView::hwInfo(UseqHwInfo& h) { (void)h; return false; }

// the track as the views name it: 1..12 (SONG), L1..L12 (LIVE)
USEQ_FLASHMEM static void useq_hw_track(char* b, size_t n) {
  const uint8_t t = useqSel.track;
  if (useq_is_live_track(t)) snprintf(b, n, PSTR("TRACK L%u"), (unsigned)(t - USEQ_LIVE_FIRST + 1));
  else snprintf(b, n, PSTR("TRACK %u"), (unsigned)(t + 1));
}

USEQ_FLASHMEM static void useq_hw_info(UseqHwInfo& h) {
  h.l1[0] = h.l2[0] = 0;
  h.ring = false;
  if (s_tabsFocused) {
    snprintf(h.l1, sizeof h.l1, PSTR("TAB %s"), view()->label());
    strcpy(h.l2, PSTR("PUSH:OPEN"));
    return;
  }
  if (view()->hwInfo(h)) return;
  switch (s_tab) {                                // the shell's default: the selection
  case USEQ_TAB_SONG:  snprintf(h.l1, sizeof h.l1, PSTR("SONG ROW%u"), (unsigned)(useqSel.row + 1)); break;
  case USEQ_TAB_CHAIN: snprintf(h.l1, sizeof h.l1, PSTR("CHAIN %02u"), (unsigned)useqSel.chain); break;
  default:             strlcpy(h.l1, view()->label(), sizeof h.l1); break;
  }
  useq_hw_track(h.l2, sizeof h.l2);
}

// the right LED ring (set_led_ring_source): 1 = off, 2 = value
USEQ_FLASHMEM static uint8_t useq_hw_ring(int16_t& v, int16_t& lo, int16_t& hi) {
  UseqHwInfo h;
  useq_hw_info(h);
  if (!h.ring) { s_hwLastKey = 0; return 1; }
  const uint32_t key = useq_hash(h.l1, 2166136261UL + s_tab);   // the same field: the same name
  if (key == s_hwLastKey && h.v != s_hwLastV) s_hwHoldUntil = millis() + USEQ_HW_HOLD_MS;
  s_hwLastKey = key;
  s_hwLastV = h.v;
  if (!global_edit_state && (int32_t)(millis() - s_hwHoldUntil) >= 0) return 1;
  v = h.v; lo = h.lo; hi = h.hi;
  return 2;
}

USEQ_FLASHMEM static void useq_hw_oleds() {
#ifdef OLED_DISPLAYS
  UseqHwInfo h;
  useq_hw_info(h);
  const char* left = s_tabsFocused ? PSTR("BACK") : (global_edit_state ? PSTR("DONE") : PSTR("TABS"));
  oled_info(left, h.l1, h.l2, global_edit_state && !s_tabsFocused);
#endif
}

FLASHMEM void UI_func_unified_sequencer(uint8_t param) {
  (void)param;

  if (LCDML.FUNC_setup()) {
    s_keepInput = false;
    if (s_openTab < USEQ_TAB_COUNT) { s_tab = s_openTab; s_openTab = 0xFF; }   // opened on a tab
    useq_setup();
    useq_input_set_active(true);
    s_pageOpen = true;
#if defined APC
    apc_sequencer_page_opened();           // the pads show the pattern editor's pattern
#endif
    registerTouchHandler(useq_touch_handler);
    s_touchWasDown = numTouchPoints > 0;
    s_touchZone = 0;
    s_tabsFocused = false;
    view()->enter();
    s_needFull = true;
    fullRedraw();
    LCDML.FUNC_setLoopInterval(20);
    set_led_ring_source(useq_hw_ring);              // MAM: right LED ring
    s_hwLastKey = 0;
  }

  if (LCDML.FUNC_loop()) {
    EncoderEvents r = getEncoderEvents(ENC_R);
    EncoderEvents l = getEncoderEvents(ENC_L);
    if (!l.turned) {
      if (LCDML.BT_checkLeft()) { l.turned = true; l.dir = TurnDir::TURN_UP; }
      else if (LCDML.BT_checkRight()) { l.turned = true; l.dir = TurnDir::TURN_DN; }
    }

    // ENC_L press: content -> tab strip, tab strip -> leave the page
       // ENC_L press: view level -> tab strip -> leave the page
    if (l.pressed) {
      if (s_tabsFocused) {
        LCDML.FUNC_goBackToMenu();
      }
      else if (!view()->backToMenu()) {
        s_tabsFocused = true;
        drawTabs();
      }
    }
    else if (s_tabsFocused) {
      if (r.turned)      switchTab((int8_t)r.dir);
      else if (l.turned) switchTab((int8_t)l.dir);
      if (r.pressed) {
        s_tabsFocused = false;
        drawTabs();
        view()->focus();
      }
    }
    else if (r.turned || l.turned || r.pressed || r.longPressed) {
      if (view()->encoder(r, l) == USEQ_ENC_TO_TABS) {
        s_tabsFocused = true;
        drawTabs();
      }
    }

    useq_loop();
    {
      static bool wasFull = false;
      const bool full = useqRecorder.layersFull();
      if (full && !wasFull) useq_ui_message(PSTR("ALL 4 LAYERS USED"));
      wasFull = full;
    }
    previewService();
    prefSaveService(false);
    useq_activity_service();
    view()->periodic();
    useq_hw_oleds();                                // MAM: OLEDs (only a changed text is sent)

    if (s_needFull) {
      fullRedraw();
    }
    else {
      drawStatus(false);
      if (view()->dirty) {
        view()->dirty = false;
        view()->draw(false);
      }
    }
  }

  if (LCDML.FUNC_close()) {
    view()->leave();
    useq_preview_stop();
    prefSaveService(true);                         // a changed STEP PREVIEW is not lost
    s_pageOpen = false;
#if defined APC
    if (!s_keepInput) apc_sequencer_page_closed();
#endif
    // the input stays active: the keyboard zones of the Chord / Song Arranger
    // work on every page; notes held through the selected track are released
    if (!s_keepInput) useq_input_all_off();
    unregisterTouchHandler();
    set_led_ring_source(NULL);
    display.fillScreen(COLOR_BACKGROUND);
  }
}

// ============================================================================
//  List view
// ============================================================================
USEQ_FLASHMEM uint8_t UseqListView::visibleCount() const {
  uint8_t n = 0;
  for (uint8_t i = 0; i < count_; i++)
    if (!items_[i].visible || items_[i].visible()) n++;
  return n;
}

USEQ_FLASHMEM uint8_t UseqListView::mapVisible(uint8_t visIndex) const {
  uint8_t n = 0;
  for (uint8_t i = 0; i < count_; i++) {
    if (items_[i].visible && !items_[i].visible()) continue;
    if (n == visIndex) return i;
    n++;
  }
  return count_ ? count_ - 1 : 0;
}

USEQ_FLASHMEM uint8_t UseqListView::cursorVisIndex() const {
  uint8_t n = 0;
  for (uint8_t i = 0; i < count_ && i < cursor_; i++)
    if (!items_[i].visible || items_[i].visible()) n++;
  return n;
}

USEQ_FLASHMEM uint8_t UseqListView::visibleRows() const {
  return (uint8_t)((CONTENT_H - TITLE_H - BAR_H) / ROW_H);
}

USEQ_FLASHMEM void UseqListView::valueText(uint8_t i, char* buf) {
  const UseqListItem& it = items_[i];
  if (it.action) {
    if (confirmItem_ == (int8_t)i) { strcpy(buf, PSTR("PRESS AGAIN")); return; }
    if (!it.get) { strcpy(buf, PSTR("...")); return; }
  }
  if (!it.get) { buf[0] = 0; return; }
  const int16_t v = it.get();
  if (it.format) it.format(v, buf);
  else sprintf(buf, PSTR("%d"), v);
}

// OLEDs / LED ring: the row's label and value; a value row gives its range to the ring
USEQ_FLASHMEM bool UseqListView::hwInfo(UseqHwInfo& h) {
  if (cursor_ >= count_) return false;
  const UseqListItem& it = items_[cursor_];
  strlcpy(h.l1, it.label ? it.label : "", sizeof h.l1);
  char buf[24];
  valueText(cursor_, buf);
  if (!it.get && it.action && confirmItem_ != (int8_t)cursor_) strcpy(buf, PSTR("PUSH:RUN"));
  strlcpy(h.l2, buf, sizeof h.l2);
  h.ring = it.get && it.maxV > it.minV;
  if (h.ring) { h.v = it.get(); h.lo = it.minV; h.hi = it.maxV; }
  return true;
}

USEQ_FLASHMEM void UseqListView::enter() {
  global_edit_state = false;
  confirmItem_ = -1;
  // the cursor may point at a row that is hidden now
  if (items_[cursor_].visible && !items_[cursor_].visible()) cursor_ = mapVisible(0);
}



USEQ_FLASHMEM void UseqListView::drawRow(uint8_t vis) {
  if (vis < scroll_ || vis >= scroll_ + visibleRows()) return;
  const uint8_t i = mapVisible(vis);
  const int16_t y = CONTENT_Y + TITLE_H + (int16_t)(vis - scroll_) * ROW_H;
  const bool sel = (i == cursor_);
  // live sequencer scheme: selected = dark cyan, being edited = red
  const uint16_t bg = sel ? (global_edit_state ? RED : DX_DARKCYAN) : COLOR_BACKGROUND;
  const UseqListItem& it = items_[i];
  const bool readOnly = !it.action && !it.set;
  char buf[24];
  valueText(i, buf);
  // two fields per row, drawn only when their text or colors changed
  const uint16_t slot = (uint16_t)(vis - scroll_) * 2;
  // info rows (no value to change, no action): grey, black on the selection
  // color so they stay readable there
  const uint16_t lfg = readOnly ? (sel ? COLOR_BACKGROUND : GREY2) : (sel ? COLOR_SYSTEXT : GREY1);
  ug_field(cache_, slot, 0, y, VALUE_X, ROW_H, it.label, 6, 4, lfg, bg);
  // GLOW (as the firmware's menus): the selected value, not being edited,
  // on a pulsing grey with dark text
  if (sel && glowBg_ && !global_edit_state && it.get)
    ug_field(cache_, slot + 1, VALUE_X, y, valueWidth(), ROW_H, buf, 0, 4, COLOR_BACKGROUND, glowBg_);
  else
    ug_field(cache_, slot + 1, VALUE_X, y, valueWidth(), ROW_H, buf, 0, 4, COLOR_SYSTEXT, bg);
  if (i < MAX_ITEMS && it.get) lastValues_[i] = it.get();
}

USEQ_FLASHMEM void UseqListView::drawBar() {
  const int16_t y = H - BAR_H;                  // separator line: only on a full redraw
  const UseqListItem& it = items_[cursor_];
  const char* hint = it.action ? (it.set ? PSTR("L:VAL PRESS:RUN") : PSTR("PRESS: RUN"))          // 16 chars fit
    : (global_edit_state ? PSTR("R/L:VAL PRESS:OK") : PSTR("PRESS:EDIT L:VAL"));
  if (!it.action && !it.set) hint = "";
  ug_field(cache_, CK_ROWS, 0, y + 1, 104, BAR_H - 1, hint, 4, 9, GREY2, COLOR_BACKGROUND);
  ug_field_c(cache_, CK_ROWS + 4, 108, y + 3, 42, BAR_H - 5, PSTR("UP"), GREY1, GREY3);     // a screen of rows
  ug_field_c(cache_, CK_ROWS + 5, 152, y + 3, 42, BAR_H - 5, PSTR("DN"), GREY1, GREY3);
  const bool canChange = it.set != nullptr;
  // - and + : 61 px each, 2 px gaps like UP / DN, + ends at the right border (319)
  ug_field_c(cache_, CK_ROWS + 1, 196, y + 3, 61, BAR_H - 5, "-", canChange ? GREY1 : GREY2, canChange ? GREY3 : GREY4);
  ug_field_c(cache_, CK_ROWS + 2, 259, y + 3, 61, BAR_H - 5, "+", canChange ? GREY1 : GREY2, canChange ? GREY3 : GREY4);
}

USEQ_FLASHMEM void UseqListView::draw(bool full) {
  const uint8_t vc = visibleCount();
  if (vc != lastVisCount_) full = true;
  lastVisCount_ = vc;
  if (full) {
    ug_fill(0, CONTENT_Y, W, CONTENT_H, COLOR_BACKGROUND);
    ug_text(6, CONTENT_Y + 3, title_, GREY1, COLOR_BACKGROUND);
    ug_hline(0, H - BAR_H, W, GREY3);
    cache_.clear();
  }
  const uint8_t rows = visibleRows();
  const uint8_t cv = cursorVisIndex();
  if (cv < scroll_) scroll_ = cv;
  if (cv >= scroll_ + rows) scroll_ = cv - rows + 1;
  if (scroll_ + rows > vc) scroll_ = (vc > rows) ? vc - rows : 0;
  for (uint8_t v = scroll_; v < scroll_ + rows; v++) {
    if (v < vc) drawRow(v);
    else {
      const int16_t y = CONTENT_Y + TITLE_H + (int16_t)(v - scroll_) * ROW_H;
      const uint16_t slot = (uint16_t)(v - scroll_) * 2;
      ug_field(cache_, slot, 0, y, VALUE_X, ROW_H, "", 0, 0, COLOR_BACKGROUND, COLOR_BACKGROUND);
      ug_field(cache_, slot + 1, VALUE_X, y, valueWidth(), ROW_H, "", 0, 0, COLOR_BACKGROUND, COLOR_BACKGROUND);
    }
  }
  // scroll hint
  ug_field(cache_, CK_ROWS + 3, W - 12, CONTENT_Y + 3, 8, 8, (vc > rows) ? (scroll_ + rows < vc ? "v" : "^") : "", 0, 0,
    GREY2, COLOR_BACKGROUND);
  drawBar();
}

USEQ_FLASHMEM uint16_t useq_glow_bg() {
#if defined GLOW
  // a soft pulse (1.6 s): dark grey .. light grey
  const float ph = (float)(millis() % 1600) / 1600.0f;
  const float e = expf(-((ph - 0.5f) * (ph - 0.5f)) / (2.0f * 0.04f));
  const uint8_t v = (uint8_t)(40 + 170 * e);
  const uint16_t c = (uint16_t)(((v >> 3) << 11) | ((v >> 2) << 5) | (v >> 3));
  return c ? c : 1;
#else
  return 0;
#endif
}

USEQ_FLASHMEM bool useq_glow_due(uint8_t id) {
#if defined GLOW
  static uint32_t last[4] = { 0, 0, 0, 0 };
  if (id >= 4 || millis() - last[id] < 66) return false;
  last[id] = millis();
  return true;
#else
  (void)id;
  return false;
#endif
}

USEQ_FLASHMEM void UseqListView::periodic() {
  if (confirmItem_ >= 0 && (int32_t)(millis() - confirmUntil_) > 0) {
    const uint8_t i = (uint8_t)confirmItem_;
    confirmItem_ = -1;
    (void)i;
    dirty = true;
  }
#if defined GLOW
  if (!global_edit_state && cursor_ < count_ && items_[cursor_].get) {   // the selected value pulses
    if (useq_glow_due(0)) { glowBg_ = useq_glow_bg(); drawRow(cursorVisIndex()); }
  }
  else if (global_edit_state && glowBg_) { glowBg_ = 0; drawRow(cursorVisIndex()); }
#endif
  // values that change elsewhere (BPM from MIDI clock, playing position ...)
  const uint8_t vc = visibleCount();
  if (vc != lastVisCount_) { dirty = true; return; }
  const uint8_t rows = visibleRows();
  for (uint8_t v = scroll_; v < scroll_ + rows && v < vc; v++) {
    const uint8_t i = mapVisible(v);
    if (i < MAX_ITEMS && items_[i].get && items_[i].get() != lastValues_[i]) drawRow(v);
  }
}

USEQ_FLASHMEM void UseqListView::moveCursor(int8_t d) {
  const uint8_t vc = visibleCount();
  if (!vc) return;
  int16_t v = (int16_t)cursorVisIndex() + d;
  if (v < 0) v = 0;
  if (v >= vc) v = vc - 1;
  const uint8_t old = cursorVisIndex();
  cursor_ = mapVisible((uint8_t)v);
  confirmItem_ = -1;
  const uint8_t rows = visibleRows();
  if (v < scroll_ || v >= scroll_ + rows) {
    dirty = true;      // scrolled: redraw all rows
    return;
  }
  drawRow(old);
  drawRow((uint8_t)v);
  drawBar();
}

USEQ_FLASHMEM void UseqListView::change(int16_t d) {
  const UseqListItem& it = items_[cursor_];
  if (!it.set || !it.get) return;
  int32_t v = (int32_t)it.get() + d;
  if (v < it.minV) v = it.minV;
  if (v > it.maxV) v = it.maxV;
  it.set((int16_t)v);
  if (visibleCount() != lastVisCount_) dirty = true;
  else drawRow(cursorVisIndex());
}

USEQ_FLASHMEM void UseqListView::press() {
  const UseqListItem& it = items_[cursor_];
  if (it.action) {
    if (it.confirm && confirmItem_ != (int8_t)cursor_) {
      confirmItem_ = (int8_t)cursor_;
      confirmUntil_ = millis() + 2000;
      drawRow(cursorVisIndex());
      return;
    }
    confirmItem_ = -1;
    it.action();
    dirty = true;
    return;
  }
  if (!it.set) return;
  global_edit_state = !global_edit_state;
  drawRow(cursorVisIndex());
  drawBar();
}

USEQ_FLASHMEM UseqEncResult UseqListView::encoder(const EncoderEvents& r, const EncoderEvents& l) {
  if (r.pressed) press();
  if (global_edit_state) {
    if (r.turned) change((int8_t)r.dir);
    if (l.turned) change((int16_t)((int8_t)l.dir * (items_[cursor_].coarse ? items_[cursor_].coarse : 10)));
    return USEQ_ENC_DONE;
  }
  // the first row stops the cursor; the tab strip is reached with ENC_L press
  // only (as on SONG / CHAIN / PATT)
  if (r.turned) moveCursor((int8_t)r.dir);
  if (l.turned) change((int8_t)l.dir);
  return USEQ_ENC_DONE;
}

USEQ_FLASHMEM void UseqListView::touch(const UseqTouch& t) {
  const int16_t barY = H - BAR_H;
  if (t.y >= barY) {
    if (!(t.pressed || t.repeat)) return;
    if (t.x >= 196 && t.x < 258) change(-1);       // - : 196..256, + : 259..319
    else if (t.x >= 258) change(+1);
    else if (t.x >= 108 && t.x < 150) { global_edit_state = false; moveCursor((int8_t)-visibleRows()); dirty = true; }
    else if (t.x >= 152 && t.x < 194) { global_edit_state = false; moveCursor((int8_t)visibleRows()); dirty = true; }
    return;
  }
  if (!t.pressed) return;
  const int16_t rowsY = CONTENT_Y + TITLE_H;
  if (t.y < rowsY) return;
  const uint8_t v = scroll_ + (uint8_t)((t.y - rowsY) / ROW_H);
  if (v >= visibleCount() || v >= scroll_ + visibleRows()) return;
  const uint8_t i = mapVisible(v);
  if (i != cursor_) {
    const uint8_t old = cursorVisIndex();
    cursor_ = i;
    global_edit_state = false;
    confirmItem_ = -1;
    drawRow(old);
    drawRow(v);
    drawBar();
  }
  else {
    press();
  }
}
