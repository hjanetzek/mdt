// ============================================================================
//  File manager page (included by UI.cpp)
//
//    two lists side by side: left the internal SD card, right the PSRAM sample
//    slots or the external SD card; below a line about the selected entry, then
//    two rows of buttons
//
//      BACK      FOLDER UP   PAGE UP   PAGE DN      SWITCH SIDE   PSRAM / EXT.SD
//      PLAY      COPY        RENAME    NEW FOLDER   DELETE        OPEN
//
//    Touch: a tap selects an entry, a second tap opens the folder or plays the
//    sample.
//    Encoder: turn = select; push = to the buttons, on the one that fits the
//    entry (OPEN, PLAY, COPY): push again = do it, or turn to another one; turn
//    back past the first one = back to the list.
//    What deletes or replaces something asks first (press the button again).
//
//  Only fillRect(), print() and TouchButton are used to draw: these are what
//  the web remote and the ESP32 display mirror.
//  The page's data is allocated on the heap (RAM2) when it opens the first time.
// ============================================================================

constexpr uint8_t FMP_ROWS = 10, FMP_ROW_H = 12, FMP_TAB_H = 27, FMP_LIST_Y = 29, FMP_STATUS_Y = 151, FMP_STATUS_H = 13;
constexpr uint8_t FMP_NAME_LEN = 18;            // characters that can be edited
constexpr uint16_t FMP_CONFIRM_MS = 4000;

enum FmpSource : uint8_t { FMP_SD, FMP_EXT, FMP_PSRAM, FMP_NONE };
enum FmpButton : uint8_t {
  FMB_BACK, FMB_UP, FMB_PGUP, FMB_PGDN, FMB_SIDE, FMB_SOURCE,
  FMB_PLAY, FMB_COPY, FMB_RENAME, FMB_NEWDIR, FMB_DELETE, FMB_OPEN, FMB_COUNT
};
enum FmpLook : uint8_t { FML_HIDDEN, FML_OFF, FML_ON, FML_MAIN, FML_ASK, FML_FOCUS };

struct FmpPane {
  FmpSource source = FMP_NONE;
  String path = "/";
  std::vector<storage_file_t> files;            // cards only; ".." comes first below the root
  uint16_t sel = 0, skip = 0;
  bool card_ok = false;
};

struct FmPage {
  FmpPane pane[2];
  uint8_t active = 0;                           // the side the buttons work on
  bool bar = false;                             // the encoder is on the buttons
  uint8_t focus = FMB_PLAY;
  uint8_t ask = FMB_COUNT;                      // the button that waits for its second press
  uint32_t ask_ms = 0;
  uint8_t look[FMB_COUNT];                      // the buttons as drawn
  uint8_t label[FMB_COUNT];
  uint8_t naming = 0;                           // 1: rename, 2: new folder
  bool name_latch = false;
  String old_name;
};
static FmPage* fmp = nullptr;
#ifdef SECOND_SD
extern void check_external_sd_card(void);     // MicroDexed-touch.ino
#endif

// ---- the cards -------------------------------------------------------------

FLASHMEM static SDClass& fmp_card(FmpSource s)
{
#ifdef SECOND_SD
  if (s == FMP_EXT) return SD_EXTERNAL;
#endif
  return SD;
}

FLASHMEM static bool fmp_is_card(uint8_t p) { return fmp->pane[p].source == FMP_SD || fmp->pane[p].source == FMP_EXT; }

FLASHMEM static String fmp_join(const String& dir, const String& name)
{
  return dir.length() > 1 ? dir + "/" + name : String("/") + name;
}

FLASHMEM static bool fmp_before(const storage_file_t& a, const storage_file_t& b)
{
  if (a.isDirectory != b.isDirectory) return a.isDirectory;      // folders first
  return strcasecmp(a.name.c_str(), b.name.c_str()) < 0;
}

// read the folder of a side; it falls back to the root if it is gone
FLASHMEM static void fmp_load(uint8_t p)
{
  FmpPane& n = fmp->pane[p];
  n.files.clear();
  if (!fmp_is_card(p)) return;
  SDClass& sd = fmp_card(n.source);
  File dir = sd.open(n.path.c_str());
  if ((!dir || !dir.isDirectory()) && n.path.length() > 1) {
    if (dir) dir.close();
    n.path = "/";
    n.sel = n.skip = 0;
    dir = sd.open("/");
  }
  n.card_ok = dir && dir.isDirectory();
  if (n.card_ok) {
    while (true) {
      File f = dir.openNextFile();
      if (!f) break;
      const char* name = f.name();
      if (strcmp(name, PSTR("System Volume Information")) != 0 && strncmp(name, PSTR("._"), 2) != 0) {
        storage_file_t e;
        e.name = name;
        e.isDirectory = f.isDirectory();
        e.size = e.isDirectory ? 0 : f.size();
        n.files.push_back(e);
      }
      f.close();
    }
    std::sort(n.files.begin(), n.files.end(), fmp_before);
    if (n.path.length() > 1) {
      storage_file_t up;
      up.name = "..";
      up.isDirectory = true;
      up.size = 0;
      n.files.insert(n.files.begin(), up);
    }
  }
  if (dir) dir.close();
}

FLASHMEM static uint16_t fmp_count(uint8_t p)
{
#ifdef COMPILE_FOR_PSRAM
  if (fmp->pane[p].source == FMP_PSRAM) return NUM_CUSTOM_SAMPLES;
#endif
  return fmp->pane[p].files.size();
}

// the selected file or folder of a card, NULL: nothing there
FLASHMEM static const storage_file_t* fmp_entry(uint8_t p)
{
  const FmpPane& n = fmp->pane[p];
  return fmp_is_card(p) && n.sel < n.files.size() ? &n.files[n.sel] : nullptr;
}

FLASHMEM static bool fmp_is_up(const storage_file_t* e) { return e && e->isDirectory && strcmp(e->name.c_str(), "..") == 0; }

// ---- the PSRAM sample slots ------------------------------------------------

#ifdef COMPILE_FOR_PSRAM
FLASHMEM static drum_config_t& fmp_slot(uint16_t i) { return drum_config[NUM_STATIC_PITCHED_SAMPLES + i]; }

FLASHMEM static bool fmp_slot_loaded(uint16_t i)
{
  const drum_config_t& d = fmp_slot(i);
  return d.drum_data != nullptr && d.len > 0 && d.len <= 10000000;
}

// a slot whose file was not found keeps its path (the performance names it): not free
FLASHMEM static bool fmp_slot_free(uint16_t i) { return !fmp_slot_loaded(i) && customSamples[i].filepath[0] == '\0'; }

FLASHMEM static void fmp_slot_clear(uint16_t i)
{
  drum_config_t& d = fmp_slot(i);
  if (d.drum_data != nullptr) sampleLoader.unloadSample(d.drum_data, d.len * 2);
  d.drum_data = nullptr;
  d.len = 0;
  d.filename[0] = '\0';
  snprintf(d.name, sizeof(d.name), PSTR("CUSTOM%02d"), (int)i + 1);
  customSamples[i].filepath[0] = '\0';
}

// the first free slot from start on (it goes on at the first one), -1: all are used
FLASHMEM static int16_t fmp_next_free_slot(uint16_t start)
{
  for (uint16_t k = 0; k < NUM_CUSTOM_SAMPLES; k++) {
    const uint16_t i = (start + k) % NUM_CUSTOM_SAMPLES;
    if (fmp_slot_free(i)) return i;
  }
  return -1;
}
#endif

// ---- drawing ---------------------------------------------------------------

FLASHMEM static int16_t fmp_x(uint8_t p) { return p ? 161 : 0; }
FLASHMEM static int16_t fmp_w() { return fmp->pane[1].source == FMP_NONE ? DISPLAY_WIDTH : 159; }

FLASHMEM static void fmp_size_text(char* b, size_t n, uint32_t size)
{
  if (size < 1000) snprintf(b, n, PSTR("%uB"), (unsigned)size);
  else if (size < 1000UL * 1024) snprintf(b, n, PSTR("%uK"), (unsigned)((size + 1023) / 1024));
  else if (size < 10UL * 1048576) snprintf(b, n, PSTR("%u.%uM"), (unsigned)(size / 1048576), (unsigned)(size % 1048576 * 10 / 1048576));
  else snprintf(b, n, PSTR("%uM"), (unsigned)(size / 1048576));
}

// the head of a list: what it is, how large, where we are; a line in the
// accent colour marks the side the buttons work on
FLASHMEM static void fmp_draw_tab(uint8_t p)
{
  const FmpPane& n = fmp->pane[p];
  if (n.source == FMP_NONE) return;
  const bool on = fmp->active == p;
  const uint16_t bg = COLOR_BACKGROUND;
  const int16_t x = fmp_x(p), w = fmp_w();
  const uint8_t chars = (w - 8) / CHAR_width_small;
  char right[16] = "", line[56] = "";
  pk_fill(x, 0, w, FMP_TAB_H - 2, bg);
  pk_fill(x, FMP_TAB_H - 2, w, 2, on ? COLOR_PITCHSMP : GREY3);
#ifdef COMPILE_FOR_PSRAM
  if (n.source == FMP_PSRAM) {
    uint16_t used = 0;
    for (uint16_t i = 0; i < NUM_CUSTOM_SAMPLES; i++) used += fmp_slot_loaded(i);
    snprintf(right, sizeof(right), PSTR("%u/%u"), (unsigned)used, (unsigned)NUM_CUSTOM_SAMPLES);
    // how full the memory is
    const uint32_t total = (uint32_t)external_psram_size * 1048576;
    const uint32_t taken = total > psram_free_bytes ? total - psram_free_bytes : 0;
    const uint16_t bar = total ? (uint64_t)taken * 56 / total : 0;
    pk_fill(x + 4, 15, 58, 7, GREY3);
    if (bar) pk_fill(x + 5, 16, bar, 5, bar > 50 ? RED : on ? COLOR_PITCHSMP : GREY2);
    snprintf(line, sizeof(line), PSTR("%u.%u MB FREE"), (unsigned)(psram_free_bytes / 1048576), (unsigned)(psram_free_bytes % 1048576 * 10 / 1048576));
    pk_text(x + 68, 15, line, chars - 11, on ? GREY1 : GREY2, bg);
  }
  else
#endif
  {
    if (n.card_ok) {
      snprintf(right, sizeof(right), PSTR("%u GB"), (unsigned)((fmp_card(n.source).totalSize() + 500000000ULL) / 1000000000ULL));
      const int len = n.path.length();                // a long path: its end
      if (len > chars) snprintf(line, sizeof(line), PSTR("..%s"), n.path.c_str() + len - chars + 2);
      else strlcpy(line, n.path.c_str(), sizeof(line));
    }
    else strlcpy(line, PSTR("NO CARD"), sizeof(line));
    pk_text(x + 4, 15, line, chars, !n.card_ok || on ? RED : GREY2, bg);
  }
  pk_text(x + 4, 4, n.source == FMP_SD ? PSTR("SD CARD") : n.source == FMP_EXT ? PSTR("EXTERNAL SD") : PSTR("PSRAM SAMPLES"), 13, on ? COLOR_SYSTEXT : GREY2, bg);
  const uint8_t rl = strlen(right);
  pk_text(x + w - 4 - rl * CHAR_width_small, 4, right, rl, on ? GREY1 : GREY2, bg);
}

FLASHMEM static void fmp_draw_row(uint8_t p, uint8_t row)
{
  const FmpPane& n = fmp->pane[p];
  if (n.source == FMP_NONE) return;
  const uint16_t i = n.skip + row;
  const int16_t x = fmp_x(p), y = FMP_LIST_Y + row * FMP_ROW_H, w = fmp_w();
  const bool sel = i == n.sel && i < fmp_count(p);
  const uint16_t bg = !sel ? (row & 1 ? GREY4 : COLOR_BACKGROUND) : fmp->active == p ? DX_DARKCYAN : GREY3;
  pk_fill(x, y, w - 5, FMP_ROW_H, bg);
  if (i >= fmp_count(p)) {
    if (row == 1 && fmp_is_card(p) && n.files.size() <= (n.path.length() > 1 ? 1u : 0u))
      pk_text(x + 15, y + 2, n.card_ok ? PSTR("EMPTY FOLDER") : PSTR("NO CARD FOUND"), 13, GREY2, bg);
    return;
  }
  const uint16_t fg = sel && fmp->active != p ? GREY1 : COLOR_SYSTEXT;
  const uint8_t name_chars = (w - 5 - 15 - 5 * CHAR_width_small) / CHAR_width_small;
  char size[12] = "";
#ifdef COMPILE_FOR_PSRAM
  if (n.source == FMP_PSRAM) {
    const drum_config_t& d = fmp_slot(i);
    const bool loaded = fmp_slot_loaded(i);
    snprintf(size, sizeof(size), PSTR("%02u"), (unsigned)i + 1);
    pk_text(x + 2, y + 2, size, 2, sel ? fg : COLOR_PITCHSMP, bg);
    size[0] = '\0';
    if (loaded) fmp_size_text(size, sizeof(size), d.len * 2);
    pk_text(x + 18, y + 2, loaded || !fmp_slot_free(i) ? d.name : PSTR("- FREE -"), name_chars, loaded ? fg : sel ? GREY1 : GREY2, bg);
  }
  else
#endif
  {
    const storage_file_t& e = n.files[i];
    if (fmp_is_up(&e)) {                              // an arrow up
      pk_fill(x + 6, y + 2, 2, 8, GREY1);
      pk_fill(x + 4, y + 4, 6, 1, GREY1);
      pk_fill(x + 5, y + 3, 4, 1, GREY1);
    }
    else if (e.isDirectory) {                         // a folder
      pk_fill(x + 3, y + 2, 4, 2, YELLOW);
      pk_fill(x + 3, y + 4, 9, 6, YELLOW);
    }
    else if (fm_is_wav(e.name)) {                     // a sample
      const uint16_t c = sel ? COLOR_SYSTEXT : COLOR_PITCHSMP;
      pk_fill(x + 3, y + 4, 2, 4, c);
      pk_fill(x + 6, y + 2, 2, 8, c);
      pk_fill(x + 9, y + 3, 2, 6, c);
    }
    else {                                            // any other file: a sheet
      pk_fill(x + 4, y + 2, 6, 8, GREY2);
      pk_fill(x + 5, y + 4, 4, 1, bg);
      pk_fill(x + 5, y + 6, 4, 1, bg);
    }
    if (!e.isDirectory) fmp_size_text(size, sizeof(size), e.size);
    const bool cut = e.name.length() > name_chars;
    pk_text(x + 15, y + 2, fmp_is_up(&e) ? PSTR(".. FOLDER UP") : e.name.c_str(), name_chars, fg, bg);
    if (cut) pk_text(x + 15 + (name_chars - 1) * CHAR_width_small, y + 2, "~", 1, GREY2, bg);
  }
  const uint8_t sl = strlen(size);
  pk_text(x + w - 7 - sl * CHAR_width_small, y + 2, size, sl, sel ? GREY1 : COLOR_DRUMS, bg);
}

FLASHMEM static void fmp_draw_list(uint8_t p)
{
  const FmpPane& n = fmp->pane[p];
  if (n.source == FMP_NONE) return;
  for (uint8_t r = 0; r < FMP_ROWS; r++) fmp_draw_row(p, r);
  const uint16_t count = fmp_count(p), h = FMP_ROWS * FMP_ROW_H;
  const int16_t x = fmp_x(p) + fmp_w() - 4;
  pk_fill(x - 1, FMP_LIST_Y, 5, h, COLOR_BACKGROUND);
  if (count > FMP_ROWS) {
    const uint16_t size = max((uint32_t)h * FMP_ROWS / count, (uint32_t)8);
    pk_fill(x + 1, FMP_LIST_Y, 2, h, GREY3);
    pk_fill(x, FMP_LIST_Y + (uint32_t)(h - size) * n.skip / (count - FMP_ROWS), 4, size, fmp->active == p ? COLOR_PITCHSMP : GREY2);
  }
}

// the line below the lists, with a coloured tag for what is selected
FLASHMEM static void fmp_status(const char* tag, uint16_t tag_color, const char* text, uint16_t color)
{
  pk_fill(0, FMP_STATUS_Y, DISPLAY_WIDTH, FMP_STATUS_H, GREY4);
  if (tag) {
    pk_fill(2, FMP_STATUS_Y + 1, 30, FMP_STATUS_H - 2, tag_color);
    pk_text(5, FMP_STATUS_Y + 3, tag, 4, tag_color == YELLOW || tag_color == GREY1 ? COLOR_BACKGROUND : COLOR_SYSTEXT, tag_color);
    pk_text(38, FMP_STATUS_Y + 3, text, 46, color, GREY4);
  }
  else pk_text(5, FMP_STATUS_Y + 3, text, 52, color, GREY4);
}

FLASHMEM static void fmp_message(const char* text, uint16_t color = COLOR_SYSTEXT)
{
  fmp_status(nullptr, 0, text, color);
}

// the selected entry with its full name
FLASHMEM static void fmp_draw_status()
{
  char t[56] = "";
  const char* tag = nullptr;
  uint16_t tag_color = GREY2;
#ifdef COMPILE_FOR_PSRAM
  const FmpPane& n = fmp->pane[fmp->active];
  if (n.source == FMP_PSRAM) {
    tag = PSTR("SLOT");
    if (fmp_slot_loaded(n.sel)) {
      const drum_config_t& d = fmp_slot(n.sel);
      tag_color = COLOR_PITCHSMP;
      snprintf(t, sizeof(t), PSTR("%u  %.17s  %s  %u KB"), (unsigned)n.sel + 1, d.filename, d.numChannels == 2 ? "STEREO" : "MONO", (unsigned)(d.len * 2 / 1024));
    }
    else if (!fmp_slot_free(n.sel)) {
      tag_color = RED;
      snprintf(t, sizeof(t), PSTR("%u  %.17s: FILE NOT FOUND"), (unsigned)n.sel + 1, fmp_slot(n.sel).filename);
    }
    else snprintf(t, sizeof(t), PSTR("%u IS FREE: COPY A .WAV FILE INTO IT"), (unsigned)n.sel + 1);
  }
#endif
  if (const storage_file_t* e = fmp_entry(fmp->active)) {
    if (fmp_is_up(e)) {
      tag = PSTR(" UP");
      tag_color = GREY1;
      strlcpy(t, PSTR("BACK TO THE FOLDER ABOVE"), sizeof(t));
    }
    else if (e->isDirectory) {
      tag = PSTR("DIR");
      tag_color = YELLOW;
      snprintf(t, sizeof(t), PSTR("%.46s"), e->name.c_str());
    }
    else {
      const bool wav = fm_is_wav(e->name);
      char size[12];
      fmp_size_text(size, sizeof(size), e->size);
      tag = wav ? PSTR("WAV") : PSTR("FILE");
      tag_color = wav ? COLOR_PITCHSMP : GREY2;
      snprintf(t, sizeof(t), PSTR("%.38s  %s"), e->name.c_str(), size);
    }
  }
  fmp_status(tag, tag_color, t, GREY1);
}

// ---- the buttons -----------------------------------------------------------

FLASHMEM static FmpLook fmp_button_look(uint8_t b)
{
  const FmpPane& n = fmp->pane[fmp->active];
  const FmpPane& other = fmp->pane[fmp->active ^ 1];
  const storage_file_t* e = fmp_entry(fmp->active);
  const bool card = fmp_is_card(fmp->active);
  const bool item = e && !fmp_is_up(e);
  if (fmp->ask == b) return FML_ASK;
  switch (b) {
  case FMB_BACK: return FML_ON;
  case FMB_UP: return card && n.path.length() > 1 ? FML_ON : FML_OFF;
  case FMB_PGUP: return n.sel > 0 ? FML_ON : FML_OFF;
  case FMB_PGDN: return n.sel + 1 < fmp_count(fmp->active) ? FML_ON : FML_OFF;
  case FMB_SIDE: return other.source == FMP_NONE ? FML_HIDDEN : FML_ON;
  case FMB_SOURCE:
#if defined(COMPILE_FOR_PSRAM) && defined(SECOND_SD)
    return FML_ON;
#else
    return FML_HIDDEN;
#endif
  case FMB_PLAY:
#ifdef COMPILE_FOR_PSRAM
    if (n.source == FMP_PSRAM) return fmp_slot_loaded(n.sel) ? FML_MAIN : FML_OFF;
    return item && !e->isDirectory && fm_is_wav(e->name) ? FML_MAIN : FML_OFF;
#else
    return FML_HIDDEN;
#endif
  case FMB_COPY:
    if (other.source == FMP_NONE) return FML_HIDDEN;
    if (!item) return FML_OFF;
    if (other.source == FMP_PSRAM) return !e->isDirectory && fm_is_wav(e->name) ? FML_ON : FML_OFF;
    return other.card_ok ? FML_ON : FML_OFF;
  case FMB_RENAME: return item ? FML_ON : FML_OFF;
  case FMB_NEWDIR: return card && n.card_ok ? FML_ON : FML_OFF;
  case FMB_DELETE:
#ifdef COMPILE_FOR_PSRAM
    if (n.source == FMP_PSRAM) return fmp_slot_free(n.sel) ? FML_OFF : FML_ON;
#endif
    return item ? FML_ON : FML_OFF;
  case FMB_OPEN: return e && e->isDirectory ? FML_MAIN : FML_OFF;
  default: return FML_HIDDEN;
  }
}

FLASHMEM static void fmp_draw_buttons(bool all = false)
{
  static const char text[FMB_COUNT][2][8] PROGMEM = {
    { "GO", "BACK" }, { "FOLDER", "UP" }, { "PAGE", "UP" }, { "PAGE", "DN" }, { "SWITCH", "SIDE" }, { "SHOW", "" },
    { "PLAY", "SAMPLE" }, { "COPY TO", "" }, { "RENAME", "" }, { "NEW", "FOLDER" }, { "DELETE", "" }, { "OPEN", "FOLDER" }
  };
  static const uint8_t colors[] PROGMEM = {           // by FmpLook
    TouchButton::BUTTON_NORMAL, TouchButton::BUTTON_INACTIVE, TouchButton::BUTTON_NORMAL, TouchButton::BUTTON_ACTIVE,
    TouchButton::BUTTON_RED, TouchButton::BUTTON_BLUE
  };
  const FmpSource there = fmp->pane[fmp->active ^ 1].source;
  const storage_file_t* e = fmp_entry(fmp->active);
  // what is selected: 0 a file, 1 a folder, 2 a sample slot
  const uint8_t kind = fmp->pane[fmp->active].source == FMP_PSRAM ? 2 : e && e->isDirectory ? 1 : 0;
  for (uint8_t b = 0; b < FMB_COUNT; b++) {
    FmpLook look = fmp_button_look(b);
    if (fmp->bar && fmp->focus == b && look != FML_HIDDEN && look != FML_ASK) look = FML_FOCUS;
    const uint8_t label = b == FMB_COPY ? there : b == FMB_SOURCE ? fmp->pane[1].source : b == FMB_DELETE || b == FMB_RENAME ? kind : 0;
    if (!all && fmp->look[b] == look && fmp->label[b] == label) continue;
    fmp->look[b] = look;
    fmp->label[b] = label;                            // (what its text depends on)
    const uint16_t x = GRID.X[b % 6], y = GRID.Y[4 + b / 6];
    if (look == FML_HIDDEN) {
      TouchButton::clearButton(x, y, COLOR_BACKGROUND);
      continue;
    }
    const char* t = text[b][0];
    const char* u = text[b][1];
    if (b == FMB_COPY) u = there == FMP_PSRAM ? PSTR("PSRAM") : there == FMP_EXT ? PSTR("EXT.SD") : PSTR("SD CARD");
    else if (b == FMB_SOURCE) u = label == FMP_PSRAM ? PSTR("EXT.SD") : PSTR("PSRAM");
    else if (b == FMB_DELETE || b == FMB_RENAME) u = kind == 2 ? PSTR("SAMPLE") : kind ? PSTR("FOLDER") : PSTR("FILE");
    if (look == FML_ASK) t = PSTR("SURE?");
    TouchButton::drawButton(x, y, t, u, (TouchButton::Color)colors[look]);
  }
}

FLASHMEM static void fmp_draw_all()
{
  display.fillScreen(COLOR_BACKGROUND);
  for (uint8_t p = 0; p < 2; p++) {
    fmp_draw_tab(p);
    fmp_draw_list(p);
  }
  fmp_draw_status();
  fmp_draw_buttons(true);
}

// ---- selecting -------------------------------------------------------------

FLASHMEM static void fmp_no_question()
{
  fmp->ask = FMB_COUNT;
}

FLASHMEM static void fmp_scroll_to_selection(uint8_t p)
{
  FmpPane& n = fmp->pane[p];
  const uint16_t count = fmp_count(p);
  if (n.sel >= count) n.sel = count ? count - 1 : 0;
  if (n.sel < n.skip) n.skip = n.sel;
  if (n.sel >= n.skip + FMP_ROWS) n.skip = n.sel - FMP_ROWS + 1;
  if (n.skip + FMP_ROWS > count) n.skip = count > FMP_ROWS ? count - FMP_ROWS : 0;
}

FLASHMEM static void fmp_select(uint8_t p, int32_t i)
{
  FmpPane& n = fmp->pane[p];
  const uint16_t old_sel = n.sel, old_skip = n.skip;
  n.sel = constrain(i, 0, max((int32_t)fmp_count(p) - 1, (int32_t)0));
  fmp_scroll_to_selection(p);
  if (n.skip != old_skip) fmp_draw_list(p);
  else if (n.sel != old_sel) {
    fmp_draw_row(p, old_sel - n.skip);
    fmp_draw_row(p, n.sel - n.skip);
  }
}

FLASHMEM static void fmp_activate(uint8_t p)
{
  if (fmp->pane[p].source == FMP_NONE || fmp->active == p) return;
  fmp->active = p;
  for (uint8_t k = 0; k < 2; k++) {
    fmp_draw_tab(k);
    const FmpPane& n = fmp->pane[k];
    fmp_draw_row(k, n.sel - n.skip);
  }
}

FLASHMEM static void fmp_reload(uint8_t p, const char* select_name = nullptr)
{
  FmpPane& n = fmp->pane[p];
  fmp_load(p);
  if (select_name)
    for (uint16_t i = 0; i < n.files.size(); i++)
      if (strcmp(n.files[i].name.c_str(), select_name) == 0) n.sel = i;
  fmp_scroll_to_selection(p);
  fmp_draw_tab(p);
  fmp_draw_list(p);
}

FLASHMEM static void fmp_folder_up()
{
  FmpPane& n = fmp->pane[fmp->active];
  if (!fmp_is_card(fmp->active) || n.path.length() < 2) return;
  const int slash = n.path.lastIndexOf('/');
  const String from = n.path.substring(slash + 1);
  n.path = slash > 0 ? n.path.substring(0, slash) : String("/");
  n.sel = n.skip = 0;
  fmp_reload(fmp->active, from.c_str());          // the folder we came from is selected
}

// open the selected folder
FLASHMEM static void fmp_open()
{
  FmpPane& n = fmp->pane[fmp->active];
  const storage_file_t* e = fmp_entry(fmp->active);
  if (!e || !e->isDirectory) return;
  if (fmp_is_up(e)) {
    fmp_folder_up();
    return;
  }
  n.path = fmp_join(n.path, e->name);
  n.sel = n.skip = 0;
  fmp_reload(fmp->active);
}

// ---- copy, delete ----------------------------------------------------------

#ifdef SECOND_SD
FLASHMEM static void fmp_progress(const char* what, uint32_t done, uint32_t total)
{
  if (done == 0) fmp_message(what, YELLOW);
  const uint16_t w = total ? (uint64_t)done * DISPLAY_WIDTH / total : DISPLAY_WIDTH;
  pk_fill(0, FMP_STATUS_Y + FMP_STATUS_H - 2, w, 2, COLOR_PITCHSMP);
  if (w < DISPLAY_WIDTH) pk_fill(w, FMP_STATUS_Y + FMP_STATUS_H - 2, DISPLAY_WIDTH - w, 2, GREY3);
}

FLASHMEM static bool fmp_copy_file(SDClass& from, const String& a, SDClass& to, const String& b)
{
  constexpr uint32_t PIECE = 4096;
  File src = from.open(a.c_str());
  if (!src) return false;
  if (to.exists(b.c_str())) to.remove(b.c_str());
  File dst = to.open(b.c_str(), FILE_WRITE);
  uint8_t* buf = (uint8_t*)malloc(PIECE);          // (heap: RAM2)
  bool ok = dst && buf;
  const uint32_t total = src.size();
  uint32_t done = 0;
  char t[56];
  snprintf(t, sizeof(t), PSTR("COPYING %.44s"), a.c_str() + a.lastIndexOf('/') + 1);
  fmp_progress(t, 0, total);
  while (ok && done < total) {
    const uint32_t n = src.read(buf, min(PIECE, total - done));
    ok = n > 0 && n <= PIECE && dst.write(buf, n) == n;
    done += n;
    if (ok && (done % 65536 == 0 || done == total)) fmp_progress(t, done, total);
  }
  free(buf);
  src.close();
  if (dst) dst.close();
  if (!ok) to.remove(b.c_str());                   // no half files
  return ok;
}

FLASHMEM static bool fmp_copy_tree(SDClass& from, const String& a, SDClass& to, const String& b)
{
  File dir = from.open(a.c_str());
  if (!dir) return false;
  if (!dir.isDirectory()) {
    dir.close();
    return fmp_copy_file(from, a, to, b);
  }
  bool ok = to.exists(b.c_str()) || to.mkdir(b.c_str());
  while (ok) {
    File f = dir.openNextFile();
    if (!f) break;
    const String name = f.name();
    f.close();
    if (name.c_str()[0] != '.') ok = fmp_copy_tree(from, a + "/" + name, to, b + "/" + name);
  }
  dir.close();
  return ok;
}
#endif

FLASHMEM static bool fmp_delete_tree(SDClass& sd, const String& path)
{
  File dir = sd.open(path.c_str());
  if (!dir) return false;
  if (!dir.isDirectory()) {
    dir.close();
    return sd.remove(path.c_str());
  }
  bool ok = true;
  while (true) {
    File f = dir.openNextFile();
    if (!f) break;
    const String name = f.name();
    const bool folder = f.isDirectory();
    f.close();
    if (folder) ok &= fmp_delete_tree(sd, path + "/" + name);
    else ok &= sd.remove((path + "/" + name).c_str());
  }
  dir.close();
  return sd.rmdir(path.c_str()) && ok;
}

// ask once: false, and the button turns red until its second press
FLASHMEM static bool fmp_sure(uint8_t button, const char* question)
{
  if (fmp->ask == button) {
    fmp_no_question();
    return true;
  }
  fmp->ask = button;
  fmp->ask_ms = millis();
  fmp_message(question, COLOR_DRUMS);
  return false;
}

#ifdef COMPILE_FOR_PSRAM
FLASHMEM static void fmp_copy_to_psram(const storage_file_t& e, const FmpPane& n)
{
  FmpPane& slots = fmp->pane[fmp->active ^ 1];
  const uint16_t i = slots.sel;
  char t[56];
  if (n.source != FMP_SD) {
    fmp_message(PSTR("COPY IT TO THE INTERNAL SD CARD FIRST"), COLOR_DRUMS);
    return;
  }
  if (e.name.length() > FILENAME_MAX_LEN - 1 || n.path.length() > FULLPATH_MAX_LEN - 1) {
    snprintf(t, sizeof(t), PSTR("NAME TOO LONG: AT MOST %u CHARACTERS, RENAME IT"), (unsigned)FILENAME_MAX_LEN - 1);
    fmp_message(t, COLOR_DRUMS);
    return;
  }
  if (!fmp_slot_free(i)) {
    snprintf(t, sizeof(t), PSTR("REPLACE SLOT %u (%.14s)? PRESS AGAIN"), (unsigned)i + 1, fmp_slot(i).name);
    if (!fmp_sure(FMB_COPY, t)) return;
  }
  snprintf(t, sizeof(t), PSTR("LOADING %.44s"), e.name.c_str());
  fmp_message(t, YELLOW);
  const String name = e.name;
  WAV_preview_PSRAM.stop();
  drum_config_t& d = fmp_slot(i);
  sampleLoader.loadSampleToDrums(fmp_join(n.path, name), d, SD);
  if (d.drum_data == nullptr) {
    d.len = 0;
    fmp_slot_clear(i);
    strlcpy(t, PSTR("NOT LOADED: NO WAV FILE, OR TOO LARGE FOR THE PSRAM"), sizeof(t));
  }
  else {
    customSamples[i].start = 0;                    // 0%
    customSamples[i].end = 1000;                   // 100%
    customSamples[i].loopType = 0;                 // looptype_none
    strlcpy(customSamples[i].filepath, n.path.c_str(), FULLPATH_MAX_LEN);
    d.drum_class = DRUM_POLY;                      // default is poly
    strlcpy(d.filename, name.c_str(), FILENAME_MAX_LEN);
    strip_extension(name.c_str(), d.name, 14);
    const int16_t next = fmp_next_free_slot(i + 1);
    if (next >= 0) {
      slots.sel = next;                            // ready for the next file
      snprintf(t, sizeof(t), PSTR("LOADED INTO SLOT %u"), (unsigned)i + 1);
    }
    else snprintf(t, sizeof(t), PSTR("LOADED INTO SLOT %u. ALL SLOTS ARE USED NOW"), (unsigned)i + 1);
  }
  fmp_scroll_to_selection(fmp->active ^ 1);
  fmp_draw_tab(fmp->active ^ 1);
  fmp_draw_list(fmp->active ^ 1);
  fmp_message(t, d.drum_data ? GREEN : RED);
}

FLASHMEM static void fmp_play()
{
  const FmpPane& n = fmp->pane[fmp->active];
  if (n.source == FMP_PSRAM) {
    previewWavSlot(fmp_slot(n.sel));
    return;
  }
  const storage_file_t* e = fmp_entry(fmp->active);
  if (!e) return;
  WAV_preview_PSRAM.stop();
  sampleLoader.loadSampleToDrums(fmp_join(n.path, e->name), previewSlot, fmp_card(n.source));
  if (previewSlot.drum_data != nullptr) previewWavSlot(previewSlot);
  else fmp_message(PSTR("CANNOT PLAY IT: NO WAV FILE, OR TOO LARGE"), RED);
}
#endif

FLASHMEM static void fmp_copy()
{
#if defined(COMPILE_FOR_PSRAM) || defined(SECOND_SD)
  const uint8_t to = fmp->active ^ 1;
  const FmpPane& n = fmp->pane[fmp->active];
  const storage_file_t* e = fmp_entry(fmp->active);
  if (!e) return;
#ifdef COMPILE_FOR_PSRAM
  if (fmp->pane[to].source == FMP_PSRAM) {
    fmp_copy_to_psram(*e, n);
    return;
  }
#endif
#ifdef SECOND_SD
  const String name = e->name;
  const String a = fmp_join(n.path, name), b = fmp_join(fmp->pane[to].path, name);
  SDClass& card = fmp_card(fmp->pane[to].source);
  char t[56];
  if (card.exists(b.c_str())) {
    snprintf(t, sizeof(t), PSTR("%.24s EXISTS THERE. REPLACE IT?"), name.c_str());
    if (!fmp_sure(FMB_COPY, t)) return;
  }
  const bool ok = fmp_copy_tree(fmp_card(n.source), a, card, b);
  fmp_reload(to, name.c_str());
  fmp_message(ok ? PSTR("COPIED") : PSTR("COPY FAILED: CARD FULL OR WRITE PROTECTED?"), ok ? GREEN : RED);
#endif
#endif
}

FLASHMEM static void fmp_delete()
{
  FmpPane& n = fmp->pane[fmp->active];
  char t[56];
#ifdef COMPILE_FOR_PSRAM
  if (n.source == FMP_PSRAM) {
    snprintf(t, sizeof(t), PSTR("REMOVE %.14s FROM SLOT %u? PRESS AGAIN"), fmp_slot(n.sel).name, (unsigned)n.sel + 1);
    if (!fmp_sure(FMB_DELETE, t)) return;
    fmp_slot_clear(n.sel);
    fmp_draw_tab(fmp->active);
    fmp_draw_row(fmp->active, n.sel - n.skip);
    fmp_message(PSTR("REMOVED (THE FILE ON THE SD CARD IS KEPT)"), GREEN);
    return;
  }
#endif
  const storage_file_t* e = fmp_entry(fmp->active);
  if (!e || fmp_is_up(e)) return;
  if (e->isDirectory) snprintf(t, sizeof(t), PSTR("DELETE %.14s + ALL ITS FILES? PRESS AGAIN"), e->name.c_str());
  else snprintf(t, sizeof(t), PSTR("DELETE %.28s? PRESS AGAIN"), e->name.c_str());
  if (!fmp_sure(FMB_DELETE, t)) return;
  fmp_message(PSTR("DELETING ..."), YELLOW);
  const bool ok = fmp_delete_tree(fmp_card(n.source), fmp_join(n.path, e->name));
  fmp_reload(fmp->active);
  fmp_message(ok ? PSTR("DELETED") : PSTR("DELETE FAILED"), ok ? GREEN : RED);
}

// ---- rename, new folder: the keyboard --------------------------------------

FLASHMEM static void fmp_name_start(uint8_t mode)
{
  const storage_file_t* e = fmp_entry(fmp->active);
  char name[FMP_NAME_LEN + 1] = "NEW";
  fmp->old_name = "";
  if (mode == 1) {
    if (!e) return;
    const int dot = e->isDirectory ? -1 : e->name.lastIndexOf('.');
    const int len = dot > 0 ? dot : (int)e->name.length();      // the extension stays
    if (len > FMP_NAME_LEN) {
      fmp_message(PSTR("NAME TOO LONG TO EDIT IT HERE: USE THE WEB REMOTE"), COLOR_DRUMS);
      return;
    }
    snprintf(name, sizeof(name), PSTR("%.*s"), len, e->name.c_str());
    fmp->old_name = e->name;
  }
  fmp->naming = mode;
  fmp->name_latch = true;                          // the touch on the button must end first
  strcpy(edit_string_global, name);
  display.fillScreen(COLOR_BACKGROUND);
  display.setTextSize(2);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  setCursor_textGrid(1, 1);
  display.print(mode == 1 ? F("RENAME") : F("NEW FOLDER"));
  UI_select_name(2, 1, FMP_NAME_LEN, true);
  virtual_typewriter_init(0);
  virtual_typewriter_active = true;
  TouchButton::drawButton(GRID.X[0], GRID.Y[5], PSTR("CANCEL"), PSTR(" "), TouchButton::BUTTON_NORMAL);
}

FLASHMEM static void fmp_name_end(bool save)
{
  const uint8_t mode = fmp->naming;
  FmpPane& n = fmp->pane[fmp->active];
  const char* message = nullptr;
  bool ok = false;
  fmp->naming = 0;
  fmp->bar = false;
  virtual_typewriter_active = false;
  String name = edit_string_global;
  name.trim();
  if (save && name.length()) {
    SDClass& sd = fmp_card(n.source);
    if (mode == 1) {
      const int dot = fmp->old_name.lastIndexOf('.');
      const storage_file_t* e = fmp_entry(fmp->active);
      if (dot > 0 && e && !e->isDirectory) name += fmp->old_name.substring(dot);
    }
    const String to = fmp_join(n.path, name);
    if (mode == 1 && strcmp(name.c_str(), fmp->old_name.c_str()) == 0) ok = true;
    // (FAT: the same name in other letters "exists", it can be changed all the same)
    else if (sd.exists(to.c_str()) && !(mode == 1 && strcasecmp(name.c_str(), fmp->old_name.c_str()) == 0)) message = PSTR("THIS NAME EXISTS");
    else {
      ok = mode == 1 ? sd.rename(fmp_join(n.path, fmp->old_name).c_str(), to.c_str()) : sd.mkdir(to.c_str());
      message = ok ? (mode == 1 ? PSTR("RENAMED") : PSTR("FOLDER CREATED")) : PSTR("FAILED: CARD WRITE PROTECTED?");
    }
  }
  if (ok) {
    fmp_load(fmp->active);
    for (uint16_t i = 0; i < n.files.size(); i++)
      if (strcmp(n.files[i].name.c_str(), name.c_str()) == 0) n.sel = i;
    fmp_scroll_to_selection(fmp->active);
  }
  fmp_draw_all();
  if (message) fmp_message(message, ok ? GREEN : RED);
}

FLASHMEM static void fmp_name_touch()
{
  if (numTouchPoints == 0) {
    fmp->name_latch = false;
    return;
  }
  if (fmp->name_latch) return;
  if (TouchButton::isInArea(GRID.X[0], GRID.Y[5], TouchButton::BUTTON_SIZE_X, TouchButton::BUTTON_SIZE_Y)) {
    step_buttons_armed = false;                    // (the same touch must not press BACK next)
    fmp_name_end(false);
    return;
  }
  char key = 0;
  if (!virtual_typewriter_touchloop(&key)) return;
  fmp->name_latch = true;
  if (key == VK_ENTER) {
    step_buttons_armed = false;
    fmp_name_end(true);
    return;
  }
  if (key == VK_LEFT) {
    if (edit_pos_global > 0) edit_pos_global--;
  }
  else {
    if (key != VK_RIGHT && edit_pos_global < edit_len_global) edit_string_global[edit_pos_global] = key;
    if (edit_pos_global < edit_len_global - 1) edit_pos_global++;
  }
  virtual_typewriter_update_display();
}

// ---- a button was pressed (touch or encoder) ---------------------------------

FLASHMEM static void fmp_press(uint8_t b)
{
  const FmpLook look = fmp_button_look(b);
  const FmpPane& n = fmp->pane[fmp->active];
  if (look == FML_HIDDEN) return;
  if (look == FML_OFF) {                             // say why nothing happens
    fmp_no_question();
    fmp_draw_buttons();
    if (b == FMB_PLAY || (b == FMB_COPY && fmp->pane[fmp->active ^ 1].source == FMP_PSRAM)) fmp_message(PSTR("SELECT A .WAV FILE FIRST"), COLOR_DRUMS);
    else if (b == FMB_COPY && n.source != FMP_PSRAM && fmp_entry(fmp->active) && !fmp_is_up(fmp_entry(fmp->active))) fmp_message(PSTR("NO CARD IN THE OTHER SLOT"), COLOR_DRUMS);
    else if (b >= FMB_COPY) fmp_message(PSTR("NOT POSSIBLE WITH THIS SELECTION"), COLOR_DRUMS);
    return;
  }
  if (b != fmp->ask) fmp_no_question();
  bool status = false;                               // show the selected entry again
  switch (b) {
  case FMB_BACK: LCDML.BT_quit(); return;
  case FMB_UP: fmp_folder_up(); status = true; break;
  case FMB_PGUP: fmp_select(fmp->active, (int32_t)n.sel - FMP_ROWS); status = true; break;
  case FMB_PGDN: fmp_select(fmp->active, (int32_t)n.sel + FMP_ROWS); status = true; break;
  case FMB_SIDE: fmp_activate(fmp->active ^ 1); status = true; break;
#if defined(COMPILE_FOR_PSRAM) && defined(SECOND_SD)
  case FMB_SOURCE: {
    FmpPane& r = fmp->pane[1];
    r.source = r.source == FMP_PSRAM ? FMP_EXT : FMP_PSRAM;
    r.path = "/";
    r.sel = r.skip = 0;
    if (r.source == FMP_EXT) {
      fmp_load(1);
      if (!r.card_ok) {                              // the card may have been put in later
        fmp_message(PSTR("LOOKING FOR THE EXTERNAL CARD ..."), YELLOW);
        check_external_sd_card();
      }
    }
    else r.sel = max((int16_t)0, fmp_next_free_slot(0));
    fmp_reload(1);
    status = true;
    break;
  }
#endif
#ifdef COMPILE_FOR_PSRAM
  case FMB_PLAY: fmp_play(); break;
#endif
  case FMB_COPY: fmp_copy(); break;
  case FMB_RENAME: fmp_name_start(1); break;
  case FMB_NEWDIR: fmp_name_start(2); break;
  case FMB_DELETE: fmp_delete(); break;
  case FMB_OPEN: fmp_open(); status = true; break;
  default: break;
  }
  if (fmp->naming) return;
  // the encoder goes back to the list, except where a second push makes sense
  if (fmp->ask == FMB_COUNT && b != FMB_PLAY && b != FMB_PGUP && b != FMB_PGDN) fmp->bar = false;
  if (status) fmp_draw_status();
  fmp_draw_buttons();
}

// what a second tap on the selected entry does; false: nothing
FLASHMEM static bool fmp_default_action()
{
  const FmpLook open = fmp_button_look(FMB_OPEN);
  const uint8_t b = open == FML_MAIN ? FMB_OPEN : FMB_PLAY;
  if (b == FMB_PLAY && fmp_button_look(FMB_PLAY) != FML_MAIN) return false;
  fmp_press(b);
  return true;
}

// the encoder's way through the buttons: what is done with an entry first
static const uint8_t fmp_order[FMB_COUNT] PROGMEM = {
  FMB_OPEN, FMB_PLAY, FMB_COPY, FMB_RENAME, FMB_DELETE, FMB_NEWDIR, FMB_SIDE, FMB_SOURCE, FMB_UP, FMB_PGUP, FMB_PGDN, FMB_BACK
};

FLASHMEM static void handle_touchscreen_file_manager()
{
  if (!fmp) return;
  if (fmp->naming) {
    fmp_name_touch();
    return;
  }
  if (fmp->ask != FMB_COUNT && millis() - fmp->ask_ms > FMP_CONFIRM_MS) {   // no second press
    fmp_no_question();
    fmp_draw_status();
    fmp_draw_buttons();
  }
  const bool tap = TouchButton::isAreaPressed(0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT);
  if (numTouchPoints == 0) step_buttons_armed = true;
  if (!tap || !step_buttons_armed) return;
  const int16_t x = ts.p.x, y = ts.p.y;

  if (y >= GRID.Y[4]) {                              // the buttons
    const uint8_t column = x / (TouchButton::BUTTON_SIZE_X + TouchButton::BUTTON_SPACING);
    if (column > 5) return;
    fmp->bar = false;
    fmp_press((y >= GRID.Y[5] ? 6 : 0) + column);
    return;
  }
  const uint8_t p = fmp->pane[1].source != FMP_NONE && x >= 160 ? 1 : 0;
  if (y >= FMP_LIST_Y + FMP_ROWS * FMP_ROW_H) return;
  const bool same_side = fmp->active == p;
  fmp->bar = false;
  fmp_no_question();
  fmp_activate(p);
  if (y >= FMP_LIST_Y) {
    const FmpPane& n = fmp->pane[p];
    const uint16_t count = fmp_count(p), i = n.skip + (y - FMP_LIST_Y) / FMP_ROW_H;
    if (count > FMP_ROWS && x >= fmp_x(p) + fmp_w() - 12)          // the scroll bar
      fmp_select(p, (int32_t)(y - FMP_LIST_Y) * count / (FMP_ROWS * FMP_ROW_H));
    else if (i < count) {
      if (same_side && i == n.sel && fmp_default_action()) return;
      fmp_select(p, i);
    }
  }
  fmp_draw_status();
  fmp_draw_buttons();
}

// a long push of the left encoder: one folder up
FLASHMEM void fmp_encoder_folder_up()
{
  if (!fmp || fmp->naming) return;
  fmp_press(FMB_UP);
}

FLASHMEM static void fmp_encoder(const EncoderEvents& e)
{
  if (fmp->naming) {
    if ((e.turned || e.pressed) && UI_select_name(2, 1, FMP_NAME_LEN, false)) fmp_name_end(true);
    return;
  }
  if (e.turned) {
    fmp_no_question();
    if (fmp->bar) {
      int8_t k = 0;
      while (k < FMB_COUNT - 1 && fmp_order[k] != fmp->focus) k++;
      do k += e.dir; while (k >= 0 && k < FMB_COUNT && fmp_button_look(fmp_order[k]) <= FML_OFF);
      if (k < 0) fmp->bar = false;                   // back to the list
      else if (k < FMB_COUNT) fmp->focus = fmp_order[k];
    }
    else fmp_select(fmp->active, (int32_t)fmp->pane[fmp->active].sel + e.dir * constrain((int)e.speed, 1, 5));
    fmp_draw_status();
    fmp_draw_buttons();
  }
  if (e.pressed) {
    if (fmp->bar) fmp_press(fmp->focus);
    else {
      fmp->bar = true;                               // to the buttons: the first one that works
      for (uint8_t k = 0; k < FMB_COUNT; k++)
        if (fmp_button_look(fmp_order[k]) > FML_OFF) { fmp->focus = fmp_order[k]; break; }
      fmp_draw_buttons();
    }
  }
}

FLASHMEM void UI_func_file_manager(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    static const char folders[][11] PROGMEM = { "CUSTOM", "RECORDINGS", "MIDI", "BRAIDS", "DRUMS" };
    if (!fmp) {
      fmp = new FmPage();
      fmp->pane[0].source = FMP_SD;
      // auto create missing folders if needed
      for (uint8_t i = 0; i < 4 && sd_card_internal > 0; i++)
        if (!SD.exists(folders[i])) SD.mkdir(folders[i]);
#if defined(COMPILE_FOR_PSRAM)
      fmp->pane[1].source = FMP_PSRAM;
      fmp->pane[1].sel = max((int16_t)0, fmp_next_free_slot(0));
#elif defined(SECOND_SD)
      fmp->pane[1].source = FMP_EXT;
#endif
    }
    if (fmp->naming) {                               // (left with the keyboard open)
      fmp->naming = 0;
      virtual_typewriter_active = false;
    }
    fmp_no_question();
    encoderDir[ENC_R].reset();
    step_buttons_armed = false;                      // the touch that opened the page must end first
    registerTouchHandler(handle_touchscreen_file_manager);
    for (uint8_t p = 0; p < 2; p++) {
      fmp_load(p);
      fmp_scroll_to_selection(p);
    }
    fmp_draw_all();
  }

  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    fmp_encoder(getEncoderEvents(ENC_R));
  }

  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
#ifdef COMPILE_FOR_PSRAM
    if (previewSlot.drum_data != nullptr) {
      WAV_preview_PSRAM.stop();
      sampleLoader.unloadSample(previewSlot.drum_data, previewSlot.len * 2); // 16bit value
      previewSlot.drum_data = nullptr;
      previewSlot.len = 0;
    }
#endif
    // the folder and the selection stay for the next time, the lists are read again
    for (uint8_t p = 0; p < 2; p++) std::vector<storage_file_t>().swap(fmp->pane[p].files);
    fmp->bar = false;
    virtual_typewriter_active = false;
    unregisterTouchHandler();
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  }
}
