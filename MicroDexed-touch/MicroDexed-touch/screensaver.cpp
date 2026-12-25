#include "config.h"
#include "screensaver.h"
#include "UI.h"

#ifdef ESP_DISPLAY
#include "esp32.h"
#elif defined RA_DISPLAY
#include "display/RA8875.h"
#else
#include "display/ILI9341_t3n.h"
#endif

#include "midi_devices.h"

#if defined ESP_DISPLAY
extern espdisplay display;
#elif defined RA_DISPLAY
extern RA8875 display;
#else
extern ILI9341_t3n display;
#endif

uint8_t screensaver_brightness = 255;
uint16_t screensaver_counthue = 0;
extern uint16_t ColorHSV(uint16_t hue, uint8_t sat, uint8_t val);
extern bool remote_active;
extern config_t configuration;
extern uint8_t sd_card_internal;
bool oled_ring_screensaver_active = false;

// ------------------------------------------------------------------ boot screen
// One screen for the whole start (screensaver.h), the full display:
//   the welcome animation: random characters resolving into WELCOME TO /
//     MICRODEXED, the rest fading out (while loading a few flicker on)
//   what is loading: the phase and its percentage, a line of detail, a
//     segmented bar for all of it
//   a box for each phase: done, running (its percentage), still to come
//   the version and the time since the start
// The animation runs with the time while the loading reports progress (also
// from inside long computations: vsc::tick()), and is brought to its end at
// once when the loading is done: the start takes only as long as the loading.
// Only changed characters, segments and texts are drawn.
#include "version.h"
#include <SD.h>

namespace {
#if defined RA_DISPLAY
constexpr int kBsCols = 14, kBsRows = 6;
constexpr int kBsX0 = 10, kBsCellW = 16 + 12, kBsY0 = 6, kBsCellH = 21;
#else
// 18 columns of 12 px characters every 18 px: 318 px, centred - edge to edge
constexpr int kBsCols = 18, kBsRows = 6;
constexpr int kBsCellW = 18, kBsX0 = (DISPLAY_WIDTH - ((kBsCols - 1) * kBsCellW + 12)) / 2;
constexpr int kBsY0 = 6, kBsCellH = 21;
#endif
constexpr int kBsFadePoint = 60;     // the words have resolved
constexpr int kBsIdle = kBsFadePoint; // while loading the animation idles here:
                                     // the words resolved, the noise kept alive
constexpr int kBsGone = kBsFadePoint + 60;  // the end: the screen empty at this step
constexpr int kBsNoiseEnd = kBsGone - 40;   // the words dissolve from the end's start,
                                     // the noise from here: both gone together
// The animation goes by the clock: a step every kBsStepMs, however often it
// gets drawn - after a longer pause in the loading the steps missed are done at
// once, so it keeps its speed (fewer frames, not slower).
// (a frame shows a whole number of steps, always the same: 50 ms frames of
// 30 ms steps moved by 1, 2, 2, 1 ... of them, which looked choppy)
#if defined ESP_DISPLAY
constexpr uint32_t kBsFrameMs = 50;  // drawn this often (the serial display)
constexpr uint32_t kBsStepMs = 25;   // the animation's pace (60 steps: resolved)
#else
constexpr uint32_t kBsFrameMs = 30;
constexpr uint32_t kBsStepMs = 30;
#endif
constexpr uint32_t kBsEndStepMs = 16; // the fade-out at the end (60 steps after loading: ~1 s)
constexpr uint32_t kBsDrawMs = 50;   // the progress drawn at most this often
constexpr int kBsMargin = 1;                                  // left / right: edge to edge, as the animation
constexpr int kBsRuleY = 134;                                 // under the animation
constexpr int kBsLine1Y = 142, kBsLine2Y = 154;
constexpr int kBsSegW = 5, kBsSegs = (DISPLAY_WIDTH - 2 * kBsMargin - 8) / kBsSegW, kBsBarH = 12;
constexpr int kBsBarX = (DISPLAY_WIDTH - kBsSegs * kBsSegW) / 2, kBsBarY = 172;
constexpr int kBsChipY = 196, kBsChipH = 16;                  // the phases' boxes
constexpr int kBsStatY = DISPLAY_HEIGHT - CHAR_height_small;  // version, time: at the bottom
constexpr int kBsMaxPhases = 4;

const char kBsText1[] = "WELCOME TO";
const char kBsText2[] = "MICRODEXED";

struct BootScreen {
  bool on = false;
  char chars[kBsCols * kBsRows];
  char shown[kBsCols * kBsRows];
  uint8_t x1, y1, x2, y2;
  uint8_t scheme;                    // bs_colors[]
  bool green;                        // CLASSIC: green words instead of red ones
  int frame = 0;
  uint16_t wordColor = 0, wordColor2 = 0;   // the words' colours as drawn
  uint32_t steps = 0;                // the animation steps done (by the clock)
  uint32_t t0 = 0, lastFrame = 0, lastDraw = 0;
  uint8_t phases = 0, phase = 0;     // phase: 1.. once the first started
  const char* names[kBsMaxPhases] = {};
  float fraction = 0.0f;             // within the phase
  char title[40] = "";
  char detail[56] = "";
  int segsShown = -1, pctShown = -1, chipPctShown = -1;
  bool textDirty = true, chipsDirty = true, wordsDirty = false;
  int chipFill[kBsMaxPhases] = {};   // each box's fill as drawn (px)
} bs;
int bs_glitchCell = -1;                // a letter shown flipped (not redrawn meanwhile)

// lines as rectangles: every display has fillRect (the ESP32's no line calls)
// The colours. The words pulse between their colour and a lighter one.
struct BsColors {
  uint32_t word1, word2, noise;
  uint16_t accent, light, text, dim, line, unlit, fill, glitch;
  char name[12];
};
const BsColors bs_colors[] PROGMEM = {
  // word 1, word 2, noise (RGB); accent, light, text, dim, line, unlit, fill, glitch; name
  { 0xFF0000, 0xFF0000, 0x505050, COLOR_PITCHSMP, COLOR_SYSTEXT, GREY1, GREY2, GREY3, GREY4, 0x0188, 0xF81F, "CLASSIC" },   // (or green words)
  { 0x00FF16, 0x00FF16, 0x0C6A1C, 0x2688, 0xDFFB, 0x86D2, 0x3C69, 0x1A65, 0x0942, 0x01C1, 0xDFFB, "MATRIX" },
  { 0xFF0000, 0xFF0000, 0x6A1414, 0xE904, 0xFF1B, 0xF4D1, 0x9A48, 0x58E3, 0x2881, 0x4841, 0xFF1B, "RED ALERT" },
  { 0xFF6E00, 0xFF6E00, 0x5C3400, COLOR_ARP, 0xFF3A, 0xE54F, 0x9B48, 0x51C3, 0x28E1, 0x4940, 0xFF3A, "AMBER" },
  { 0xCBF0FF, 0x40B6FF, 0x28506C, 0x4D9F, 0xFFFF, 0xB6DE, 0x5C55, 0x2A4C, 0x1126, 0x098A, 0xFFFF, "ICE" },
  { 0xFF00A0, 0x00D6FF, 0x502878, 0xFA17, 0xFFFF, 0xCD5E, 0x8317, 0x418E, 0x20A7, 0x50A9, 0xFFFF, "SYNTHWAVE" },
  { 0xFF6E00, 0xFF162B, 0x6C2C40, COLOR_ARP, 0xFF5C, 0xF594, 0xAB0B, 0x5987, 0x28C4, 0x5902, 0xFF5C, "SUNSET" },
  { 0xAB56FF, 0xAB56FF, 0x482C78, 0x9A9F, 0xF75F, 0xC55D, 0x8356, 0x41AD, 0x20A7, 0x308B, 0xF75F, "ULTRAVIOLET" },
  { 0xB4B4B4, 0xB4B4B4, 0x505050, 0xE71C, 0xFFFF, 0xC618, 0x8410, 0x4208, 0x2124, 0x39C7, 0xFFFF, "MONO" },
  { 0x00FFD6, 0x006BFF, 0x0C4C5C, 0x1657, 0xE7FF, 0x96DB, 0x3C52, 0x1A4A, 0x0946, 0x01E9, 0xE7FF, "OCEAN" },
  { 0xFF56AB, 0x56FFC0, 0x604858, 0xFB96, 0xFFFF, 0xF65C, 0xAC13, 0x5A2A, 0x3105, 0x5948, 0xFFFF, "CANDY" },
  { 0x16FF76, 0xAB4BFF, 0x2C3868, 0x36D2, 0xF7FF, 0xB6DB, 0x6C55, 0x322D, 0x1907, 0x1A4B, 0xF7FF, "AURORA" },
  { 0xFF7620, 0x00B696, 0x5C3820, 0xE3C7, 0xFF9C, 0xE5D3, 0x9B8B, 0x51C5, 0x28E2, 0x5141, 0xFF9C, "COPPER" },
  { 0xFF206B, 0xFF8BAB, 0x602038, 0xF20F, 0xFF9E, 0xF598, 0xAAEF, 0x5968, 0x30A4, 0x5885, 0xFF9E, "ROSE" },
  { 0xFF6E00, 0x2B60FF, 0x202C68, 0x431E, 0xF79F, 0xB5DD, 0x6396, 0x31CD, 0x18E7, 0x190D, 0xF79F, "MIDNIGHT" },
  { 0x8B80FF, 0x8B80FF, 0x383090, 0x83DE, 0xFFFF, 0xBD9F, 0x735A, 0x41D3, 0x20EB, 0x3151, 0xFFFF, "8-BIT" },
};
constexpr uint8_t kBsSchemes = sizeof(bs_colors) / sizeof(bs_colors[0]);
inline const BsColors& bs_c(void) { return bs_colors[bs.scheme]; }

// sat 0..255: from white to the colour, val 0..254: from black
FLASHMEM uint16_t bs_mix(uint32_t rgb, int sat, int val)
{
  int c[3];
  for (int i = 0; i < 3; i++) {
    const int v = rgb >> (16 - 8 * i) & 255;
    c[i] = min(255, (255 - (255 - v) * sat / 255) * val / 254);
  }
  return (c[0] >> 3) << 11 | (c[1] >> 2) << 5 | c[2] >> 3;
}

inline void bs_hline(int x, int y, int w, uint16_t c) { display.fillRect(x, y, w, 1, c); }
inline void bs_vline(int x, int y, int h, uint16_t c) { display.fillRect(x, y, 1, h, c); }

inline bool bs_in_word(int x, int y, int& wi)
{
  if (y == bs.y1 && x >= bs.x1 && x < bs.x1 + 10) { wi = 1; return true; }
  if (y == bs.y2 && x >= bs.x2 && x < bs.x2 + 10) { wi = 2; return true; }
  return false;
}

// one animation step: the words' characters one code closer to their letters,
// the others one lower, towards blank (after the fade point most of them)
FLASHMEM void bs_step(int f)
{
  const bool idle = f == kBsIdle && bs.on;
  if (idle) {
    // idling (the loading goes on): new characters flare up now and then and
    // decay slowly, so the noise stays (about a third of the cells) for the
    // fade-out at the end
    const int x = random(kBsCols), y = random(kBsRows);
    int wi;
    if (!bs_in_word(x, y, wi) && random(5) == 0) bs.chars[y * kBsCols + x] = 40 + random(52);
  }
  for (int y = 0; y < kBsRows; y++)
    for (int x = 0; x < kBsCols; x++) {
      char& c = bs.chars[y * kBsCols + x];
      int wi;
      if (bs_in_word(x, y, wi) && f < kBsFadePoint) {
        const char target = wi == 1 ? kBsText1[x - bs.x1] : kBsText2[x - bs.x2];
        if (c > target) c--;
        else if (c < target) c++;
      } else if (f >= kBsFadePoint && !bs.on && (bs_in_word(x, y, wi) || f >= kBsNoiseEnd)) {
        // the end: the words dissolve first, the noise joins them later,
        // character by character (each a little lower now and then), all
        // gone at the last step
        if (c > 32 && random(3) != 0) c -= 1 + random(2);
        if (c < 32) c = 32;
        if (f >= kBsGone - 1) c = ' ';
      } else if (!bs_in_word(x, y, wi)) {
        if (idle || (!bs.on && f >= kBsFadePoint)) { if (c > 32 && random(3) == 0) c--; }   // slow while idling
        else if (c > 32 && random(2) != 0) c--;
      } else {
        c = wi == 1 ? kBsText1[x - bs.x1] : kBsText2[x - bs.x2];   // resolved
      }
    }
}

FLASHMEM void bs_draw_chars(int f)
{
  display.setTextSize(2);
#if defined RA_DISPLAY
  display.setFontSpacing(12);
#endif
  // the end (from the fade point, the loading done): everything darker step by
  // step, black at the last
  const bool ending = f >= kBsFadePoint && !bs.on;
  const int left = ending ? max(0, kBsGone - f) : kBsGone - kBsFadePoint;   // steps to go
  const int span = kBsGone - kBsFadePoint;
  const int nspan = kBsGone - kBsNoiseEnd;                                  // (the noise's)
  const int nleft = left < nspan ? left : nspan;
  const uint16_t grey = bs_mix(bs_c().noise, 255, 254 * max(0, 200 - min(f, kBsFadePoint) * 2) / 80 * nleft / nspan);
  uint8_t sat = (uint8_t)min(228, f * 4);
  if (f >= kBsFadePoint) {         // resolved: the words pulse
    const int ph = (int)(millis() / 6 % 160);
    sat = (uint8_t)(150 + (ph < 80 ? ph : 160 - ph));
  }
  // (dissolving at the end: darker step by step)
  const int val = 254 * left / span;
  const uint32_t green = 0x2BFF00;
  const uint16_t word = bs_mix(bs.green ? green : bs_c().word1, sat, val);
  const uint16_t word2 = bs_mix(bs.green ? green : bs_c().word2, sat, val);
  // the noise where it changed, then the words while their colour changes
  // (two colour changes a frame: the serial display's short packets)
  const bool wordsAnew = word != bs.wordColor || word2 != bs.wordColor2; // (it pulses in steps the display can't always show)
  bs.wordColor = word;
  bs.wordColor2 = word2;
  for (int pass = 0; pass < 2; pass++) {
    int colourSet = -1;                        // the noise 0, a word 1 / 2
    for (int y = 0; y < kBsRows; y++)
      for (int x = 0; x < kBsCols; x++) {
        const int i = y * kBsCols + x;
        int wi = 0;
        const bool inWord = bs_in_word(x, y, wi);
        if (inWord != (pass == 1) || i == bs_glitchCell) continue;
        // (ending: every visible character again, as its colour darkens)
        if (inWord ? (!wordsAnew && bs.shown[i] == bs.chars[i])
                   : (bs.shown[i] == bs.chars[i] && (!ending || bs.chars[i] == ' '))) continue;
        if (colourSet != wi) { display.setTextColor(wi == 0 ? grey : wi == 1 ? word : word2, COLOR_BACKGROUND); colourSet = wi; }
        display.setCursor(kBsX0 + x * kBsCellW, kBsY0 + y * kBsCellH);
        display.print(bs.chars[i]);
        bs.shown[i] = bs.chars[i];
      }
  }
  bs.wordsDirty = false;
#if defined RA_DISPLAY
  display.setFontSpacing(0);
#endif
}

FLASHMEM void bs_text(int x, int y, const char* t, uint16_t col, int width_chars)
{
  display.setTextSize(1);
  display.setTextColor(col, COLOR_BACKGROUND);
  display.setCursor(x, y);
  char buf[64];
  const int n = width_chars < 63 ? width_chars : 63;
  snprintf(buf, sizeof buf, "%-*.*s", n, n, t);
  display.print(buf);
}

// corner brackets around a box
FLASHMEM void bs_brackets(int x0, int y0, int x1, int y1, uint16_t c)
{
  bs_hline(x0, y0, 6, c);     bs_vline(x0, y0, 4, c);
  bs_hline(x1 - 5, y0, 6, c); bs_vline(x1, y0, 4, c);
  bs_hline(x0, y1, 6, c);     bs_vline(x0, y1 - 3, 4, c);
  bs_hline(x1 - 5, y1, 6, c); bs_vline(x1, y1 - 3, 4, c);
}

// the phases' boxes: done (the accent, OK), running (white, its percentage), to come
// A phase's box shows its progress by filling from the left, a dark colour
// behind its text. Drawn by what changed: the new strip of fill, the characters
// it passes behind, the percentage - each run of characters on one colour in
// one print (a single packet for the ESP32 display).

// characters [from, to) of a box's line, each on the colour behind its middle
FLASHMEM void bs_chip_chars(int tx, const char* line, int from, int to, int fillEnd, uint16_t col)
{
  display.setTextSize(1);
  char run[40];
  int c = from;
  while (c < to) {
    const bool filled = tx + c * CHAR_width_small + 3 < fillEnd;
    int n = 0;
    const int start = c;
    while (c < to && n < (int)sizeof run - 1 && (tx + c * CHAR_width_small + 3 < fillEnd) == filled)
      run[n++] = line[c++];
    run[n] = 0;
    display.setTextColor(col, filled ? bs_c().fill : COLOR_BACKGROUND);
    display.setCursor(tx + start * CHAR_width_small, kBsChipY + 4);
    display.print(run);
  }
}

FLASHMEM void bs_draw_chips(bool all)
{
  if (bs.phases == 0) return;
  const int gap = 6;
  const int w = (DISPLAY_WIDTH - 2 * kBsMargin - (bs.phases - 1) * gap) / bs.phases;
  const int pct = (int)(bs.fraction * 100.0f + 0.5f);
  for (int k = 0; k < bs.phases; k++) {
    const int n = k + 1;
    const bool done = n < bs.phase || (n == bs.phase && bs.fraction >= 1.0f);
    const bool running = n == bs.phase && !done;
    if (!all && !(running && pct != bs.chipPctShown)) continue;
    const int x = kBsMargin + k * (w + gap);
    const uint16_t frame = done ? bs_c().accent : running ? bs_c().light : bs_c().line;
    const uint16_t text = done ? bs_c().accent : running ? bs_c().light : bs_c().dim;
    const int chars = (w - 8) / CHAR_width_small;
    char right[6];
    if (done) snprintf(right, sizeof right, " OK");
    else if (running) snprintf(right, sizeof right, "%3d%%", pct);
    else snprintf(right, sizeof right, " --");
    char line[64];
    snprintf(line, sizeof line, "%02d %-*.*s%s", n, chars - 7, chars - 7, bs.names[k] ? bs.names[k] : "", right);
    const int len = (int)strlen(line) < chars ? (int)strlen(line) : chars;
    const int ix = x + 1, iy = kBsChipY + 1, iw = w - 2, ih = kBsChipH - 2, tx = x + 4;
    const int fw = done ? iw : running ? (int)(iw * bs.fraction) : 0;
    if (all) {
      // the whole box
      display.drawRect(x, kBsChipY, w, kBsChipH, frame);
      if (fw > 0) display.fillRect(ix, iy, fw, ih, bs_c().fill);
      if (fw < iw) display.fillRect(ix + fw, iy, iw - fw, ih, COLOR_BACKGROUND);
      bs_chip_chars(tx, line, 0, len, ix + fw, text);
    } else {
      // only what changed: the new strip (the fill only grows), the
      // characters it passes behind, the percentage
      const int old = bs.chipFill[k];
      int from = len, to = 0;
      if (fw > old) {
        display.fillRect(ix + old, iy, fw - old, ih, bs_c().fill);
        from = (ix + old - tx) / CHAR_width_small;
        to = (ix + fw - tx + CHAR_width_small - 1) / CHAR_width_small;
        if (from < 0) from = 0;
        if (to > len) to = len;
      }
      if (from < to) bs_chip_chars(tx, line, from, to, ix + fw, text);
      const int p0 = len - 4;                    // the percentage (what the strip left)
      const int start = (from < to && from <= p0 && to > p0) ? to : p0;
      if (start < len) bs_chip_chars(tx, line, start, len, ix + fw, text);
    }
    bs.chipFill[k] = fw;
    if (running) bs.chipPctShown = pct;
  }
}

// ---- the details around the progress (all cheap: a few pixels a frame) ----
//   the divider: MDT//BOOT and the data loaded cut into it, a blinking dot
//   a ruler under the bar, a pointer following its head
//   now and then a letter of the words flips for a moment (a glitch)
volatile uint32_t bs_bytes = 0;               // loaded so far (all of it)
struct BsFx {
  uint32_t dotT, glitchT, bytesT;
  bool dot;
  int ptr;
  uint32_t mbShown;
} fxs;

FLASHMEM void bs_fx_reset(void)
{
  memset(&fxs, 0, sizeof fxs);
  fxs.ptr = bs_glitchCell = -1;
  fxs.mbShown = 0xFFFFFFFF;
  bs_bytes = 0;
}

// once: the labels in the divider, the ruler's ticks
FLASHMEM void bs_fx_static(void)
{
  bs_text(12, kBsRuleY - 3, " MDT//BOOT ", bs_c().dim, 11);
  for (int q = 0; q <= 20; q++) {
    const int x = kBsBarX + (kBsSegs * kBsSegW - 2) * q / 20;
    bs_vline(x, kBsBarY + kBsBarH + 2, q % 5 ? 1 : (q % 10 ? 2 : 3), q % 5 ? bs_c().line : bs_c().dim);
  }
  fxs.mbShown = 0xFFFFFFFF;
}

// every frame (from the drawing's tick)
FLASHMEM void bs_fx_frame(uint32_t now, float total)
{
  // the blinking dot, at the divider's right end
  if (now - fxs.dotT >= 400) {
    fxs.dotT = now;
    fxs.dot = !fxs.dot;
    display.fillRect(DISPLAY_WIDTH - 9, kBsRuleY - 2, 4, 4, fxs.dot ? bs_c().accent : COLOR_BACKGROUND);
  }
  // the data loaded, in the divider (each 0.1 MB)
  const uint32_t mb10 = bs_bytes / 104858;
  if (mb10 != fxs.mbShown && now - fxs.bytesT >= 200) {
    fxs.bytesT = now;
    fxs.mbShown = mb10;
    char t[24];
    snprintf(t, sizeof t, " %lu.%lu MB LOADED ", (unsigned long)(mb10 / 10), (unsigned long)(mb10 % 10));
    const int n = (int)strlen(t);
    bs_text(DISPLAY_WIDTH - 14 - 17 * CHAR_width_small, kBsRuleY - 3, "                 ", bs_c().dim, 17);
    bs_hline(DISPLAY_WIDTH - 14 - 17 * CHAR_width_small, kBsRuleY, 17 * CHAR_width_small, bs_c().line);
    bs_text(DISPLAY_WIDTH - 14 - n * CHAR_width_small, kBsRuleY - 3, t, bs_c().dim, n);
  }
  // the pointer under the bar's head
  const int px = kBsBarX + (int)((kBsSegs * kBsSegW - 2) * total);
  if (px != fxs.ptr) {
    const int y = kBsBarY + kBsBarH + 5;
    if (fxs.ptr >= 0) display.fillRect(fxs.ptr - 2, y, 5, 3, COLOR_BACKGROUND);
    display.fillRect(px, y, 1, 1, bs_c().light);
    display.fillRect(px - 1, y + 1, 3, 1, bs_c().light);
    display.fillRect(px - 2, y + 2, 5, 1, bs_c().light);
    fxs.ptr = px;
  }
  // the glitch: while idling, about once a second a letter flips for 90 ms
  if (bs_glitchCell >= 0 && now - fxs.glitchT >= 90) {
    bs.shown[bs_glitchCell] = 0;                 // the next frame draws it as it is
    bs_glitchCell = -1;
  } else if (bs_glitchCell < 0 && bs.on && bs.frame >= kBsIdle && now - fxs.glitchT >= 700 + (uint32_t)random(900)) {
    const int w = random(2), c = random(10);
    const int x = (w ? bs.x2 : bs.x1) + c, y = w ? bs.y2 : bs.y1;
    bs_glitchCell = y * kBsCols + x;
    fxs.glitchT = now;
    display.setTextSize(2);
    display.setTextColor(bs_c().glitch, COLOR_BACKGROUND);
    display.setCursor(kBsX0 + x * kBsCellW + 2, kBsY0 + y * kBsCellH);
    display.print((char)(33 + random(58)));
  }
}

// the lower part: phase, detail, the bar, the percentage, the boxes, the time
FLASHMEM void bs_draw_progress(bool all)
{
  float total = bs.phases ? ((bs.phase > 0 ? bs.phase - 1 : 0) + bs.fraction) / (float)bs.phases : 1.0f;
  if (total > 1.0f) total = 1.0f;
  if (all) {
    bs_hline(kBsMargin, kBsRuleY, DISPLAY_WIDTH - 2 * kBsMargin, bs_c().line);
    bs_vline(kBsMargin, kBsRuleY - 3, 4, bs_c().dim);
    bs_vline(DISPLAY_WIDTH - kBsMargin - 1, kBsRuleY - 3, 4, bs_c().dim);
    bs_brackets(kBsBarX - 4, kBsBarY - 4, kBsBarX + kBsSegs * kBsSegW + 2, kBsBarY + kBsBarH + 3, bs_c().dim);
    bs.segsShown = -1;
    bs_fx_static();
  }
  if (bs.textDirty || all) {
    char line[56];
    if (bs.phase > 0) snprintf(line, sizeof line, "[%02u/%02u] %s", bs.phase, bs.phases, bs.title);
    else snprintf(line, sizeof line, "SYSTEM START");
    bs_text(kBsMargin, kBsLine1Y, line, bs_c().accent, 46);
    bs_text(kBsMargin, kBsLine2Y, bs.detail, bs_c().text, 51);
    bs_text(kBsMargin, kBsStatY, "MICRODEXED-TOUCH " VERSION, bs_c().dim, 30);
    bs.textDirty = false;
  }
  const int pct = (int)(total * 100.0f + 0.5f);
  if (pct != bs.pctShown || all) {
    char p[8];
    snprintf(p, sizeof p, "%3d%%", pct);
    bs_text(DISPLAY_WIDTH - kBsMargin - 4 * CHAR_width_small, kBsLine1Y, p, bs_c().light, 4);
    bs.pctShown = pct;
  }
  // the segments: done ones lit, the head white, the rest dark
  const int segs = (int)(total * kBsSegs + 0.5f);
  if (segs != bs.segsShown) {
    for (int k = 0; k < kBsSegs; k++) {
      const bool was = bs.segsShown >= 0 && k < bs.segsShown, now = k < segs;
      const bool head = now && k == segs - 1 && segs < kBsSegs, wasHead = bs.segsShown > 0 && k == bs.segsShown - 1;
      if (bs.segsShown >= 0 && was == now && !head && !wasHead) continue;
      const uint16_t col = head ? bs_c().light : (now ? bs_c().accent : bs_c().unlit);
      display.fillRect(kBsBarX + k * kBsSegW, kBsBarY, kBsSegW - 1, kBsBarH, col);
    }
    bs.segsShown = segs;
  }
  bs_draw_chips(all || bs.chipsDirty);
  bs.chipsDirty = false;
  char t[24];
  const uint32_t ms = millis() - bs.t0;
  snprintf(t, sizeof t, "T+%lu.%02lus", (unsigned long)(ms / 1000), (unsigned long)(ms % 1000 / 10));
  char tr[12];
  snprintf(tr, sizeof tr, "%9.9s", t);         // right-aligned to the edge
  bs_text(DISPLAY_WIDTH - kBsMargin - 9 * CHAR_width_small, kBsStatY, tr, bs_c().dim, 9);
  display.console = false;
}

// The longest pauses between two calls (nothing drew meanwhile), with where
// the loading was before and after: printed to the log at the end, to find
// what still holds the screen up on a device.
constexpr int kBsGaps = 6;
constexpr uint32_t kBsGapMs = 40;
struct BsGap { uint16_t ms; char before[30]; char after[30]; };
BsGap bs_gaps[kBsGaps];
uint32_t bs_lastCall = 0;
char bs_where[30] = "";

FLASHMEM void bs_note_gap(uint32_t now)
{
  char here[30];
  snprintf(here, sizeof here, "%.14s|%.14s", bs.title, bs.detail);
  const uint32_t gap = bs_lastCall ? now - bs_lastCall : 0;
  if (gap >= kBsGapMs) {
    int k = 0;                                   // the shortest kept goes
    for (int i = 1; i < kBsGaps; i++) if (bs_gaps[i].ms < bs_gaps[k].ms) k = i;
    if (gap > bs_gaps[k].ms) {
      bs_gaps[k].ms = (uint16_t)(gap > 65535 ? 65535 : gap);
      memcpy(bs_gaps[k].before, bs_where, sizeof bs_where);
      memcpy(bs_gaps[k].after, here, sizeof here);
    }
  }
  memcpy(bs_where, here, sizeof here);
  bs_lastCall = now;
}

FLASHMEM void bs_print_gaps(void)
{
  LOG.print(F("BOOT SCREEN: "));
  LOG.print((unsigned long)(millis() - bs.t0));
  LOG.println(F(" ms; its longest pauses:"));
  for (int i = 0; i < kBsGaps; i++) {
    if (!bs_gaps[i].ms) continue;
    LOG.print(F("  "));
    LOG.print((unsigned long)bs_gaps[i].ms);
    LOG.print(F(" ms  after ["));
    LOG.print(bs_gaps[i].before);
    LOG.print(F("]  until ["));
    LOG.print(bs_gaps[i].after);
    LOG.println(F("]"));
  }
}

// the animation up to the frame the time has reached, then the progress
FLASHMEM void bs_draw_tick(bool force)
{
  const uint32_t now = millis();
  bool drawn = force;
  if (now - bs.lastFrame >= kBsFrameMs) {
    drawn = true;
    // the steps the clock asks for since the last frame (at most a second's)
    const uint32_t due = (now - bs.t0) / kBsStepMs;
    uint32_t n = due - bs.steps;
    if (n > 1000 / kBsStepMs) n = 1000 / kBsStepMs;
    while (n--) {
      if (bs.frame < kBsIdle) bs.frame++;
      bs_step(bs.frame);
    }
    bs.steps = due;
    bs_draw_chars(bs.frame);
    // (on the beat, unless it was missed altogether)
    bs.lastFrame = now - bs.lastFrame >= 2 * kBsFrameMs ? now : bs.lastFrame + kBsFrameMs;
  }
  if (force || now - bs.lastDraw >= kBsDrawMs) {
    bs_draw_progress(false);
    bs.lastDraw = now;
    drawn = true;
  }
  if (!drawn) return;
  bs_fx_frame(now, bs.phases ? ((bs.phase > 0 ? bs.phase - 1 : 0) + bs.fraction) / (float)bs.phases : 1.0f);
}

// On the Teensy a timer interrupt draws the boot screen, every kBsFrameMs (it
// looks every kBsPollMs, so a frame that met the lock comes a moment later
// instead of not at all):
// the animation goes on also while the loading is inside a long call (an
// engine's set-up, a big file's first read) that reports nothing. The
// loading's calls then only change what is shown, under bs_lock: the
// interrupt waits while they do, and nothing else draws until
// boot_screen_end() has stopped the timer. Its priority is below the audio's.
// (Without: define BOOT_SCREEN_NO_TIMER. The ports draw from the calls.)
#if defined(__IMXRT1062__) && !defined(BOOT_SCREEN_NO_TIMER)
#define BS_TIMER 1
constexpr uint32_t kBsPollMs = 5;
IntervalTimer bs_timer;
volatile bool bs_lock = false, bs_in_isr = false;
void bs_isr(void)
{
  if (bs_lock || bs_in_isr || !bs.on) return;
  bs_in_isr = true;
  bs_draw_tick(false);
  bs_in_isr = false;
}
inline void bs_hold(void) { bs_lock = true; }
inline void bs_release(void) { bs_lock = false; }
#else
inline void bs_hold(void) {}
inline void bs_release(void) {}
#endif

// a call from the loading: the pause log, and the drawing where no timer does
FLASHMEM void bs_tick(bool force)
{
  if (!bs.on) return;
  bs_note_gap(millis());
#ifndef BS_TIMER
  bs_draw_tick(force);
#else
  (void)force;
#endif
}
}  // namespace

// for the settings page: 0 RANDOM, 1.. a scheme; nullptr: no more
FLASHMEM const char* boot_colors_name(uint8_t n)
{
  return n == 0 ? PSTR("RANDOM") : n <= kBsSchemes ? bs_colors[n - 1].name : nullptr;
}

// the colours of scheme n (1..) for the preview there: 0 word 1, 1 word 2, 2 noise,
// 3 accent, 4 light, 5 text, 6 dim, 7 line, 8 unlit, 9 fill
FLASHMEM uint16_t boot_colors_get(uint8_t n, uint8_t what)
{
  const BsColors& c = bs_colors[constrain(n, 1, kBsSchemes) - 1];
  if (what < 3) return bs_mix(what == 0 ? c.word1 : what == 1 ? c.word2 : c.noise, what < 2 ? 190 : 255, 254);
  const uint16_t v[] = { c.accent, c.light, c.text, c.dim, c.line, c.unlit, c.fill };
  return v[min(what - 3, 6)];
}

// A start differs from the last one. micros() alone does not do it: a start
// takes the same time each time, so it gave (nearly) the same numbers.
FLASHMEM static uint8_t boot_random_begin(void)
{
  uint32_t seed = micros();
#if defined(__IMXRT1062__)
  // what the end of the RAM2 holds after power on (nothing clears it) and the CPU's cycles
  const volatile uint32_t* p = (const volatile uint32_t*)0x2027E000;
  for (int i = 0; i < 2048; i++) seed = (seed ^ p[i]) * 16777619u;
  seed ^= ARM_DWT_CYCCNT;
#elif defined(__linux__)
  seed ^= (uint32_t)time(nullptr) * 2654435769u;
#endif
  // a file of two bytes: the starts counted and the last scheme (not in the EEPROM:
  // the code to write that needs RAM1)
  uint8_t kept[2] = { 0, 255 };
  const char* const path = PSTR("/bootcolr.dat");
  File f;
  if (sd_card_internal > 0) f = SD.open(path);
  if (f) {
    f.read(kept, 2);
    f.close();
  }
  const uint8_t last = kept[1];
  seed ^= (kept[0] + 1) * 2654435769u;
  randomSeed(seed ? seed : 1);
  for (int i = 0; i < 4; i++) random(2);
  const uint8_t set = configuration.sys.boot_colors;
  uint8_t scheme;
  if (set > 0 && set <= kBsSchemes) scheme = set - 1;
  else if (last < kBsSchemes) scheme = (last + 1 + random(kBsSchemes - 1)) % kBsSchemes;   // not the last one
  else scheme = random(kBsSchemes);
  kept[0]++;
  kept[1] = scheme;
  if (sd_card_internal == 0) return scheme;
  SD.remove(path);
  f = SD.open(path, FILE_WRITE);
  if (f) {
    f.write(kept, 2);
    f.close();
  }
  return scheme;
}

FLASHMEM void boot_screen_begin(uint8_t phases, const char* const* names)
{
  display.fillScreen(COLOR_BACKGROUND);
  const uint8_t scheme = boot_random_begin();
  bs = BootScreen();
  bs.scheme = scheme;
  memset(bs_gaps, 0, sizeof bs_gaps);
  bs_fx_reset();
  bs_lastCall = 0;
  bs.on = true;
  bs.phases = phases > kBsMaxPhases ? kBsMaxPhases : phases;
  for (int k = 0; k < bs.phases; k++) bs.names[k] = names ? names[k] : nullptr;
  bs.t0 = bs.lastFrame = millis();
  bs.x1 = random(kBsCols - 10 + 1);
  bs.y1 = 1 + random(2);
  bs.x2 = random(kBsCols - 10 + 1);
  bs.y2 = 3 + random(kBsRows - 4);
  bs.green = scheme == 0 && random(2) == 0;
  for (int i = 0; i < kBsCols * kBsRows; i++) {
    bs.chars[i] = 32 + random(92 - 32);
    bs.shown[i] = 0;
  }
  bs_draw_chars(0);
  bs_draw_progress(true);
#ifdef BS_TIMER
  bs_lock = false;
  bs_timer.priority(224);                      // below the audio (208) and USB
  bs_timer.begin(bs_isr, kBsPollMs * 1000);
#endif
}

FLASHMEM void boot_screen_phase(const char* title)
{
  if (!bs.on) return;
  bs_hold();
  if (bs.phase < bs.phases) bs.phase++;
  snprintf(bs.title, sizeof bs.title, "%s", title);
  bs.detail[0] = 0;
  bs.fraction = 0.0f;
  bs.textDirty = true;
  bs.chipsDirty = true;
  bs.chipPctShown = -1;
  bs_release();
  bs_tick(true);
}

FLASHMEM void boot_screen_title(const char* title)
{
  if (!bs.on || strncmp(title, bs.title, sizeof bs.title - 1) == 0) return;
  bs_hold();
  snprintf(bs.title, sizeof bs.title, "%s", title);
  bs.textDirty = true;
  bs_release();
}

FLASHMEM void boot_screen_progress(float fraction, const char* detail)
{
  if (!bs.on) return;
  bs_hold();
  if (fraction > bs.fraction) bs.fraction = fraction > 1.0f ? 1.0f : fraction;   // only forward
  if (detail && strncmp(detail, bs.detail, sizeof bs.detail - 1) != 0) {
    snprintf(bs.detail, sizeof bs.detail, "%s", detail);
    bs.textDirty = true;
  }
  bs_release();
  bs_tick(false);
}

// a piece of what is being loaded: counted (the data loaded, in the divider)
FLASHMEM void boot_screen_data(const void* p, uint32_t n)
{
  if (!bs.on || !p || !n) return;
  bs_bytes = bs_bytes + n;
}

FLASHMEM void boot_screen_poll(void)
{
  bs_tick(false);
}

FLASHMEM void boot_screen_end(void)
{
  if (!bs.on) return;
#ifdef BS_TIMER
  // the timer off, and an interrupt drawing right now finished: from here on
  // only this code draws
  bs_timer.end();
  while (bs_in_isr) { }
#endif
  // the loading is done: the bar full, the animation to its end (by the
  // clock), the words resolved
  bs.phase = bs.phases;
  bs.fraction = 1.0f;
  snprintf(bs.title, sizeof bs.title, "ALL DATA LOADED");
  snprintf(bs.detail, sizeof bs.detail, "READY");
  bs.textDirty = true;
  bs.chipsDirty = true;
  bs_note_gap(millis());
  bs.on = false;                               // (no more idle noise)
  bs_glitchCell = -1;                          // (no letter left flipped)
  bs_draw_progress(false);
  bs_fx_frame(millis(), 1.0f);                 // (the pointer at the end, all the data counted)
  // the fade-out played by the clock (a step every kBsEndStepMs, drawn as
  // often as the display allows): the words resolve, the rest fades away,
  // then the words dissolve too - nothing of the animation is left
  uint32_t t = millis();
  const uint32_t t0 = t;
  int done = bs.frame;
  while (bs.frame < kBsGone) {
    const int due = done + (int)((millis() - t0) / kBsEndStepMs);
    while (bs.frame < kBsGone && bs.frame < due) bs_step(bs.frame++);
    bs_draw_chars(bs.frame);
    bs_draw_progress(false);                   // (the timer)
    while (millis() - t < kBsFrameMs) { }      // the next frame
    t = millis();
  }
  bs_step(kBsGone - 1);
  bs_draw_chars(kBsGone);
  display.setTextSize(2);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  bs_print_gaps();
}

#ifndef ESP_DISPLAY

uint8_t const qix_num = 22;

typedef struct qix_s
{
  float x0s[qix_num] = {}, y0s[qix_num] = {}, x1s[qix_num] = {}, y1s[qix_num] = {};
  float dx0 = 3.3, dx1 = 4.4, dy0 = 4.8, dy1 = 1.3;
} qix_t;

#ifdef COMPILE_FOR_PSRAM
EXTMEM   // (RAM1 is short; PSRAM is neither cleared nor loaded at the start: qix_screensaver() sets it)
#endif
qix_s qix;
bool qix_ready = false;

/*
 * Permission is hereby granted, free of charge, to any person obtaining a copy of
 * this software and associated documentation files (the "Software"), to deal in
 * the Software without restriction, including without limitation the rights to
 * use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
 * the Software, and to permit persons to whom the Software is furnished to do so,
 * subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
 * FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
 * COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
 * IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
 * CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#ifndef Vector_H
#define Vector_H

template <class T>
class Vector2 {
public:
  T x, y;

  Vector2() :x(0), y(0) {}
  Vector2(T x, T y) : x(x), y(y) {}
  Vector2(const Vector2& v) : x(v.x), y(v.y) {}

  Vector2& operator=(const Vector2& v) {
    x = v.x;
    y = v.y;
    return *this;
  }

  bool operator==(Vector2& v) {
    return x == v.x && y == v.y;
  }

  Vector2 operator+(Vector2& v) {
    return Vector2(x + v.x, y + v.y);
  }
  Vector2 operator-(Vector2& v) {
    return Vector2(x - v.x, y - v.y);
  }

  Vector2& operator+=(Vector2& v) {
    x += v.x;
    y += v.y;
    return *this;
  }
  Vector2& operator-=(Vector2& v) {
    x -= v.x;
    y -= v.y;
    return *this;
  }

  Vector2& operator*=(double s) {
    x *= s;
    y *= s;
    return *this;
  }

  Vector2& operator/=(double s) {
    x /= s;
    y /= s;
    return *this;
  }

  Vector2& normalize() {
    if (length() == 0) return *this;
    *this *= (1.0 / length());
    return *this;
  }

  float dist(Vector2 v) const {
    Vector2 d(v.x - x, v.y - y);
    return d.length();
  }
  float length() const {
    return sqrt(x * x + y * y);
  }

  float mag() const {
    return length();
  }

  float magSq() {
    return (x * x + y * y);
  }

  void truncate(double length) {
    double angle = atan2f(y, x);
    x = length * cos(angle);
    y = length * sin(angle);
  }

  void limit(float max) {
    if (magSq() > max * max) {
      normalize();
      *this *= max;
    }
  }
};

typedef Vector2<float> PVector;

#endif

/*
 * Portions of this code are adapted from "Flocking" in "The Nature of Code" by Daniel Shiffman: http://natureofcode.com/
 * Copyright (c) 2014 Daniel Shiffman
 * http://www.shiffman.net
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of
 * this software and associated documentation files (the "Software"), to deal in
 * the Software without restriction, including without limitation the rights to
 * use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
 * the Software, and to permit persons to whom the Software is furnished to do so,
 * subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
 * FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
 * COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
 * IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
 * CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

 // Flocking
 // Daniel Shiffman <http://www.shiffman.net>
 // The Nature of Code, Spring 2009

 // Boid class
 // Methods for Separation, Cohesion, Alignment added

static const int boidCount = 70;

namespace {   // local class: its methods can be placed in flash (FLASHMEM)
class Boid {
public:

  PVector location;
  PVector velocity;
  PVector acceleration;

  float maxforce;    // Maximum steering force
  float maxspeed;    // Maximum speed

  float desiredseparation = 14;
  float neighbordist = 30;
  //float mass;

  Boid() {}

  Boid(float x, float y) {
    acceleration = PVector(0, 0);
    velocity = PVector(randomf(), randomf());
    location = PVector(x, y);
    maxspeed = 1.5;
    maxforce = 0.22;
  }

  FLASHMEM static float randomf() {
    return mapfloat(random(0, 255), 0, 255, -.5, .5);
  }

  static float mapfloat(float x, float in_min, float in_max, float out_min, float out_max) {
    return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
  }

  FLASHMEM void run(Boid boids[]) {
    flock(boids);
    update();
    wrapAroundBorders();
    //bounceOffBorders();
  }

  // Method to update location
  void update() {
    // Update velocity
    velocity += acceleration;
    // Limit speed
    velocity.limit(maxspeed);
    location += velocity;
    // Reset acceleration to 0 each cycle
    acceleration *= 0;
  }

  void applyForce(PVector force) {
    // We could add mass here if we want A = F / M
    acceleration += force;
  }

  void repelForce(PVector obstacle, float radius) {
    //Force that drives boid away from obstacle.

    PVector futPos = location + velocity; //Calculate future position for more effective behavior.
    PVector dist = obstacle - futPos;
    float d = dist.mag();

    if (d <= radius) {
      PVector repelVec = location - obstacle;
      repelVec.normalize();
      if (d != 0) { //Don't divide by zero.
        // float scale = 1.0 / d; //The closer to the obstacle, the stronger the force.
        repelVec.normalize();
        repelVec *= (maxforce * 7);
        if (repelVec.mag() < 0) { //Don't let the boids turn around to avoid the obstacle.
          repelVec.y = 0;
        }
      }
      applyForce(repelVec);
    }
  }

  // We accumulate a new acceleration each time based on three rules
  FLASHMEM void flock(Boid boids[]) {
    PVector sep = separate(boids);   // Separation
    PVector ali = align(boids);      // Alignment
    PVector coh = cohesion(boids);   // Cohesion
    // Arbitrarily weight these forces
    sep *= 1.5;
    ali *= 1.0;
    coh *= 1.0;
    // Add the force vectors to acceleration
    applyForce(sep);
    applyForce(ali);
    applyForce(coh);
  }

  // Separation
  // Method checks for nearby boids and steers away
  FLASHMEM PVector separate(Boid boids[]) {
    PVector steer = PVector(0, 0);
    int count = 0;
    // For every boid in the system, check if it's too close
    for (int i = 0; i < boidCount; i++) {
      Boid other = boids[i];
      float d = location.dist(other.location);
      // If the distance is greater than 0 and less than an arbitrary amount (0 when you are yourself)
      if ((d > 0) && (d < desiredseparation)) {
        // Calculate vector pointing away from neighbor
        PVector diff = location - other.location;
        diff.normalize();
        diff /= d;        // Weight by distance
        steer += diff;
        count++;            // Keep track of how many
      }
    }
    // Average -- divide by how many
    if (count > 0) {
      steer /= (float)count;
    }

    // As long as the vector is greater than 0
    if (steer.mag() > 0) {
      // Implement Reynolds: Steering = Desired - Velocity
      steer.normalize();
      steer *= maxspeed;
      steer -= velocity;
      steer.limit(maxforce);
    }
    return steer;
  }

  // Alignment
  // For every nearby boid in the system, calculate the average velocity
  PVector align(Boid boids[]) {
    PVector sum = PVector(0, 0);
    int count = 0;
    for (int i = 0; i < boidCount; i++) {
      Boid other = boids[i];
      float d = location.dist(other.location);
      if ((d > 0) && (d < neighbordist)) {
        sum += other.velocity;
        count++;
      }
    }
    if (count > 0) {
      sum /= (float)count;
      sum.normalize();
      sum *= maxspeed;
      PVector steer = sum - velocity;
      steer.limit(maxforce);
      return steer;
    }
    else {
      return PVector(0, 0);
    }
  }

  // Cohesion
  // For the average location (i.e. center) of all nearby boids, calculate steering vector towards that location
  PVector cohesion(Boid boids[]) {
    PVector sum = PVector(0, 0);   // Start with empty vector to accumulate all locations
    int count = 0;
    for (int i = 0; i < boidCount; i++) {
      Boid other = boids[i];
      float d = location.dist(other.location);
      if ((d > 0) && (d < neighbordist)) {
        sum += other.location; // Add location
        count++;
      }
    }
    if (count > 0) {
      sum /= count;
      return seek(sum);  // Steer towards the location
    }
    else {
      return PVector(0, 0);
    }
  }

  // A method that calculates and applies a steering force towards a target
  // STEER = DESIRED MINUS VELOCITY
  PVector seek(PVector target) {
    PVector desired = target - location;  // A vector pointing from the location to the target
    // Normalize desired and scale to maximum speed
    desired.normalize();
    desired *= maxspeed;
    // Steering = Desired minus Velocity
    PVector steer = desired - velocity;
    steer.limit(maxforce);  // Limit to maximum steering force
    return steer;
  }

  // A method that calculates a steering force towards a target
  // STEER = DESIRED MINUS VELOCITY
  void arrive(PVector target) {
    PVector desired = target - location;  // A vector pointing from the location to the target
    float d = desired.mag();
    // Normalize desired and scale with arbitrary damping within 50 pixels
    desired.normalize();
    if (d < 4) {
      float m = map(d, 0, 50, 0, maxspeed);
      desired *= m;
    }
    else {
      desired *= maxspeed;
    }

    // Steering = Desired minus Velocity
    PVector steer = desired - velocity;
    steer.limit(maxforce);  // Limit to maximum steering force
    applyForce(steer);

  }

  // Wraparound
  void wrapAroundBorders() {
    if (location.x < 0) location.x = DISPLAY_WIDTH - 1;
    if (location.y < 0) location.y = DISPLAY_HEIGHT - 1;
    if (location.x >= DISPLAY_WIDTH) location.x = 0;
    if (location.y >= DISPLAY_HEIGHT) location.y = 0;
  }

  // bool bounceOffBorders() {
  //     bool bounced = false;

  //     if (location.x >= DISPLAY_WIDTH - 1) {
  //         location.x = DISPLAY_WIDTH - 1;
  //         velocity.x *= -1;
  //         bounced = true;
  //     }
  //     else if (location.x < 0) {
  //         location.x = 0;
  //         velocity.x *= -1;
  //         bounced = true;
  //     }

  //     if (location.y >= DISPLAY_HEIGHT - 1) {
  //         location.y = DISPLAY_HEIGHT - 1;
  //         velocity.y *= -1;
  //         bounced = true;
  //     }
  //     else if (location.y < 0) {
  //         location.y = 0;
  //         velocity.y *= -1;
  //         bounced = true;
  //     }
  //     return bounced;
  // }

};
}  // namespace
/*******************************************************************************/
// start code 3d cube
/*******************************************************************************/

// variables for 3dcube
float r = 0.2; // z
float p = 0;   // x
float q = 0;   // y
float a1x, a1y, a1z;
float a2x, a2y, a2z;
float a3x, a3y, a3z;
float a4x, a4y, a4z;
float a5x, a5y, a5z;
float a6x, a6y, a6z;
float a7x, a7y, a7z;
float a8x, a8y, a8z;
float b1x, b1y;
float b2x, b2y;
float b3x, b3y;
float b4x, b4y;
float b5x, b5y;
float b6x, b6y;
float b7x, b7y;
float b8x, b8y;

float b1x_old, b1y_old;
float b2x_old, b2y_old;
float b3x_old, b3y_old;
float b4x_old, b4y_old;
float b5x_old, b5y_old;
float b6x_old, b6y_old;
float b7x_old, b7y_old;
float b8x_old, b8y_old;

float scaler = 2;
float x_rot, y_rot, z_rot;

FLASHMEM void InitializeCube(void)
{
  // define the points of the cube
  a1x = 1;
  a1y = 1;
  a1z = 1;
  a2x = 1;
  a2y = 1;
  a2z = -1;
  a3x = -1;
  a3y = 1;
  a3z = -1;
  a4x = -1;
  a4y = 1;
  a4z = 1;
  a5x = 1;
  a5y = -1;
  a5z = 1;
  a6x = 1;
  a6y = -1;
  a6z = -1;
  a7x = -1;
  a7y = -1;
  a7z = -1;
  a8x = -1;
  a8y = -1;
  a8z = 1;

  x_rot = 0.016;
  y_rot = 0.02;
  z_rot = 0.0224;

  return;
}

FLASHMEM void topolar(float a, float b, float* r, float* theta)
{
  *theta = atan2(b, a);
  *r = sqrt(pow(a, 2) + pow(b, 2));
  return;
}

FLASHMEM void torect(float r, float theta, float* a, float* b)
{
  *a = r * cos(theta);
  *b = r * sin(theta);
  return;
}

FLASHMEM void project(float ax, float ay, float az, float* bx, float* by)
{
  // three point perspective
  *bx = ax / (p * ax + q * ay + r * az + 1) * (float)9.4 * scaler + (DISPLAY_WIDTH / 2);
  *by = ay / (p * ax + q * ay + r * az + 1) * (float)9.4 * scaler + (DISPLAY_HEIGHT / 2) - 8;
}

FLASHMEM void rotate(float* a, float* b, float theta)
{
  float r, theta_new;

  topolar(*a, *b, &r, &theta_new);
  theta_new = theta_new + theta;
  torect(r, theta_new, a, b);
  return;
}

FLASHMEM void rotatex(float* ax, float* ay, float* az, float theta)
{
  rotate(ay, az, theta);
  return;
}

FLASHMEM void rotatey(float* ax, float* ay, float* az, float theta)
{
  rotate(az, ax, theta);
  return;
}

FLASHMEM void rotatez(float* ax, float* ay, float* az, float theta)
{
  rotate(ax, ay, theta);
  return;
}

FLASHMEM void RotateCubeX(float angle)
{
  // rotate the points of the the cube around the X axis
  rotatex(&a1x, &a1y, &a1z, angle);
  rotatex(&a2x, &a2y, &a2z, angle);
  rotatex(&a3x, &a3y, &a3z, angle);
  rotatex(&a4x, &a4y, &a4z, angle);
  rotatex(&a5x, &a5y, &a5z, angle);
  rotatex(&a6x, &a6y, &a6z, angle);
  rotatex(&a7x, &a7y, &a7z, angle);
  rotatex(&a8x, &a8y, &a8z, angle);
  return;
}

FLASHMEM void RotateCubeY(float angle)
{
  // rotate the points of the the cube around the Y axis
  rotatey(&a1x, &a1y, &a1z, angle);
  rotatey(&a2x, &a2y, &a2z, angle);
  rotatey(&a3x, &a3y, &a3z, angle);
  rotatey(&a4x, &a4y, &a4z, angle);
  rotatey(&a5x, &a5y, &a5z, angle);
  rotatey(&a6x, &a6y, &a6z, angle);
  rotatey(&a7x, &a7y, &a7z, angle);
  rotatey(&a8x, &a8y, &a8z, angle);
  return;
}

FLASHMEM void RotateCubeZ(float angle)
{
  // rotate the points of the cube around the Z axis
  rotatez(&a1x, &a1y, &a1z, angle);
  rotatez(&a2x, &a2y, &a2z, angle);
  rotatez(&a3x, &a3y, &a3z, angle);
  rotatez(&a4x, &a4y, &a4z, angle);
  rotatez(&a5x, &a5y, &a5z, angle);
  rotatez(&a6x, &a6y, &a6z, angle);
  rotatez(&a7x, &a7y, &a7z, angle);
  rotatez(&a8x, &a8y, &a8z, angle);
  return;
}

FLASHMEM void ProjectCube()
{
  // project the 3 points of the cube into the X,Y plane
  project(a1x, a1y, a1z, &b1x, &b1y);
  project(a2x, a2y, a2z, &b2x, &b2y);
  project(a3x, a3y, a3z, &b3x, &b3y);
  project(a4x, a4y, a4z, &b4x, &b4y);
  project(a5x, a5y, a5z, &b5x, &b5y);
  project(a6x, a6y, a6z, &b6x, &b6y);
  project(a7x, a7y, a7z, &b7x, &b7y);
  project(a8x, a8y, a8z, &b8x, &b8y);
}

FLASHMEM void DrawCube()
{
  int col = ColorHSV(screensaver_counthue, 254, screensaver_brightness);

  display.drawLine(b5x_old, b5y_old, b8x_old, b8y_old, COLOR_BACKGROUND);
  display.drawLine(b5x_old, b5y_old, b6x_old, b6y_old, COLOR_BACKGROUND);
  display.drawLine(b2x_old, b2y_old, b6x_old, b6y_old, COLOR_BACKGROUND);
  display.drawLine(b8x_old, b8y_old, b7x_old, b7y_old, COLOR_BACKGROUND);
  display.drawLine(b2x_old, b2y_old, b3x_old, b3y_old, COLOR_BACKGROUND);
  display.drawLine(b7x_old, b7y_old, b6x_old, b6y_old, COLOR_BACKGROUND);
  display.drawLine(b7x_old, b7y_old, b3x_old, b3y_old, COLOR_BACKGROUND);
  display.drawLine(b1x_old, b1y_old, b5x_old, b5y_old, COLOR_BACKGROUND);
  display.drawLine(b4x_old, b4y_old, b3x_old, b3y_old, COLOR_BACKGROUND);
  display.drawLine(b1x_old, b1y_old, b4x_old, b4y_old, COLOR_BACKGROUND);
  display.drawLine(b4x_old, b4y_old, b8x_old, b8y_old, COLOR_BACKGROUND);
  display.drawLine(b1x_old, b1y_old, b2x_old, b2y_old, COLOR_BACKGROUND);

  display.drawLine(b5x, b5y, b8x, b8y, col);
  display.drawLine(b5x, b5y, b6x, b6y, col);
  display.drawLine(b2x, b2y, b6x, b6y, col);
  display.drawLine(b8x, b8y, b7x, b7y, col);
  display.drawLine(b2x, b2y, b3x, b3y, col);
  display.drawLine(b7x, b7y, b6x, b6y, col);
  display.drawLine(b7x, b7y, b3x, b3y, col);
  display.drawLine(b1x, b1y, b5x, b5y, col);
  display.drawLine(b4x, b4y, b3x, b3y, col);
  display.drawLine(b1x, b1y, b4x, b4y, col);
  display.drawLine(b4x, b4y, b8x, b8y, col);
  display.drawLine(b1x, b1y, b2x, b2y, col);

  b1x_old = b1x;
  b1y_old = b1y;
  b2x_old = b2x;
  b2y_old = b2y;
  b3x_old = b3x;
  b3y_old = b3y;
  b4x_old = b4x;
  b4y_old = b4y;
  b5x_old = b5x;
  b5y_old = b5y;
  b6x_old = b6x;
  b6y_old = b6y;
  b7x_old = b7x;
  b7y_old = b7y;
  b8x_old = b8x;
  b8y_old = b8y;

  return;
}

FLASHMEM void qix_screensaver()
{
  if (!qix_ready) {
    qix = qix_s();
    qix_ready = true;
  }
  display.drawLine(qix.x0s[qix_num - 1], qix.y0s[qix_num - 1], qix.x1s[qix_num - 1], qix.y1s[qix_num - 1], 0);
  for (uint8_t j = 0; j < qix_num - 1; j++)
  {
    uint16_t hsv = (screensaver_counthue + 2 * j) % 360;
    display.drawLine(qix.x0s[j], qix.y0s[j], qix.x1s[j], qix.y1s[j], ColorHSV(hsv, 254, screensaver_brightness));
  }
  for (uint8_t j = qix_num - 1; j >= 1; j--)
  {
    qix.x0s[j] = qix.x0s[j - 1];
    qix.x1s[j] = qix.x1s[j - 1];
    qix.y0s[j] = qix.y0s[j - 1];
    qix.y1s[j] = qix.y1s[j - 1];
  }
  qix.x0s[0] += qix.dx0;
  qix.x1s[0] += qix.dx1;
  qix.y0s[0] += qix.dy0;
  qix.y1s[0] += qix.dy1;
#define limit(v, dv, max_v)         \
    {                               \
        if (v < 0)                  \
        {                           \
            v = 0;                  \
            dv = (rand() & 6) + 2;  \
        }                           \
        if (v >= max_v)             \
        {                           \
            v = max_v - 1;          \
            dv = -(rand() & 6) - 2; \
        }                           \
    }
  limit(qix.x0s[0], qix.dx0, TFT_HEIGHT);
  limit(qix.x1s[0], qix.dx1, TFT_HEIGHT);
  limit(qix.y0s[0], qix.dy0, TFT_WIDTH);
  limit(qix.y1s[0], qix.dy1, TFT_WIDTH);
#undef limit
}

FLASHMEM void cube_frame()
{
  // rotate the cube points around the defined axis
  RotateCubeX(x_rot);
  RotateCubeY(y_rot);
  RotateCubeZ(z_rot);

  // perform a 2D project of the 3D object onto the X,Y plane
  // with Z perspective
  ProjectCube();
  // Draw the cube on the screen
  DrawCube();
}

FLASHMEM void cube_screensaver()
{
  cube_frame();

  static float time = 0.0f;
  time += 0.05f; // Adjust this value to control animation speed

  // Smooth oscillation between 2 and 7 using sine wave
  scaler = 4.5f + 2.5f * sinf(time); // 4.5 ± 2.5 = range [2, 7]
}

/*
copyright 2007 Mike Edwards

 This program is free software; you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation; version 2 of the License.

 This program is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.
 */

 //using the algorithm from http://freespace.virgin.net/hugo.elias/models/m_perlin.html

//common:


FLASHMEM float Noise2(float x, float y)
{
  long noise;
  noise = (long)x + (long)y * 57;
  return (1.0 - ((long)(noise * (noise * noise * 15731L + 789221L) + 1376312589L) & 0x7fffffff) / 1073741824.0);
}

FLASHMEM float SmoothNoise2(float x, float y)
{
  float corners, sides, center;
  corners = (Noise2(x - 1, y - 1) + Noise2(x + 1, y - 1) + Noise2(x - 1, y + 1) + Noise2(x + 1, y + 1)) / 16;
  sides = (Noise2(x - 1, y) + Noise2(x + 1, y) + Noise2(x, y - 1) + Noise2(x, y + 1)) / 8;
  center = Noise2(x, y) / 4;
  return (corners + sides + center);
}

FLASHMEM float CosineInterpolate(float a, float b, float x)
{
  float ft = x * 3.1415927;
  float f = (1 - cos(ft)) * .5;
  return(a * (1 - f) + b * f);
}

float Interpolate(float a, float b, float x)
{
  return(CosineInterpolate(a, b, x));
}
FLASHMEM float InterpolatedNoise2(float x, float y)
{
  float v1, v2, v3, v4, i1, i2, fractionX, fractionY;
  long longX, longY;
  longX = (long)(x);
  fractionX = x - longX;
  longY = (long)(y);
  fractionY = y - longY;
  v1 = SmoothNoise2(longX, longY);
  v2 = SmoothNoise2(longX + 1, longY);
  v3 = SmoothNoise2(longX, longY + 1);
  v4 = SmoothNoise2(longX + 1, longY + 1);
  i1 = Interpolate(v1, v2, fractionX);
  i2 = Interpolate(v3, v4, fractionX);
  return(Interpolate(i1, i2, fractionY));
}
float LinearInterpolate(float a, float b, float x)
{
  return(a * (1 - x) + b * x);
}
float  persistence;

#if defined RA_DISPLAY

// Single octave of our fast integer noise (range roughly -1..1)
FLASHMEM static float single_octave(float x, float y) {
  int ix = (int)floorf(x);
  int iy = (int)floorf(y);
  float fx = x - ix;
  float fy = y - iy;

  // Hash function (same as before)
  auto hash = [](int a, int b) -> uint32_t {
    uint32_t n = a + b * 57;
    n = (n << 13) ^ n;
    return (n * (n * n * 15731 + 789221) + 1376312589) & 0x7fffffff;
    };

  uint32_t h00 = hash(ix, iy);
  uint32_t h10 = hash(ix + 1, iy);
  uint32_t h01 = hash(ix, iy + 1);
  uint32_t h11 = hash(ix + 1, iy + 1);

  // Map hash to [-1, 1]
  auto to_float = [](uint32_t h) -> float {
    return ((h % 1024) / 512.0f) - 1.0f;
    };

  float v00 = to_float(h00);
  float v10 = to_float(h10);
  float v01 = to_float(h01);
  float v11 = to_float(h11);

  // Smooth interpolation
  float sx = fx * fx * (3 - 2 * fx);
  float sy = fy * fy * (3 - 2 * fy);

  float v0 = v00 * (1 - sx) + v10 * sx;
  float v1 = v01 * (1 - sx) + v11 * sx;
  return v0 * (1 - sy) + v1 * sy;
}

// Fractal Brownian Motion (fBm) – exactly like the original but faster
FLASHMEM float PerlinNoise2(float x, float y, float persistence, int octaves) {
  float total = 0.0f;
  float frequency = 1.0f;
  float amplitude = 1.0f;
  float maxValue = 0.0f;

  for (int i = 0; i < octaves; i++) {
    total += single_octave(x * frequency, y * frequency) * amplitude;
    maxValue += amplitude;
    amplitude *= persistence;
    frequency *= 2.0f;
  }
  // Normalise to roughly [-1, 1] (original Perlin noise also does this)
  return total / maxValue;
}


// Clipping boundaries for your 640×480 area
#define TERRAIN_CLIP_X_MIN 0
#define TERRAIN_CLIP_X_MAX 639/2   // 640 - 1
#define TERRAIN_CLIP_Y_MIN 0
#define TERRAIN_CLIP_Y_MAX 479/2   // 480 - 1

// Helper: compute outcode for Cohen–Sutherland
FLASHMEM static int terrain_outcode(int16_t x, int16_t y) {
  int code = 0;
  if (x < TERRAIN_CLIP_X_MIN) code |= 1;      // left
  else if (x > TERRAIN_CLIP_X_MAX) code |= 2; // right
  if (y < TERRAIN_CLIP_Y_MIN) code |= 4;      // bottom
  else if (y > TERRAIN_CLIP_Y_MAX) code |= 8; // top
  return code;
}

// Clipped line drawing for terrain – only draws inside 640×480
FLASHMEM void drawlineClipped(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color) {
  int outcode0 = terrain_outcode(x0, y0);
  int outcode1 = terrain_outcode(x1, y1);
  bool accept = false;

  while (true) {
    if (!(outcode0 | outcode1)) {
      // Both endpoints inside – accept
      accept = true;
      break;
    }
    else if (outcode0 & outcode1) {
      // Both outside on the same side – reject completely
      break;
    }
    else {
      // Need to clip
      int outcodeOut = outcode0 ? outcode0 : outcode1;
      int16_t x, y;

      // Find intersection with clipping boundary
      if (outcodeOut & 1) { // left
        x = TERRAIN_CLIP_X_MIN;
        y = y0 + (int32_t)(y1 - y0) * (TERRAIN_CLIP_X_MIN - x0) / (x1 - x0);
      }
      else if (outcodeOut & 2) { // right
        x = TERRAIN_CLIP_X_MAX;
        y = y0 + (int32_t)(y1 - y0) * (TERRAIN_CLIP_X_MAX - x0) / (x1 - x0);
      }
      else if (outcodeOut & 4) { // bottom
        y = TERRAIN_CLIP_Y_MIN;
        x = x0 + (int32_t)(x1 - x0) * (TERRAIN_CLIP_Y_MIN - y0) / (y1 - y0);
      }
      else { // top
        y = TERRAIN_CLIP_Y_MAX;
        x = x0 + (int32_t)(x1 - x0) * (TERRAIN_CLIP_Y_MAX - y0) / (y1 - y0);
      }

      // Replace the outside point with the intersection
      if (outcodeOut == outcode0) {
        x0 = x; y0 = y;
        outcode0 = terrain_outcode(x0, y0);
      }
      else {
        x1 = x; y1 = y;
        outcode1 = terrain_outcode(x1, y1);
      }
    }
  }
  if (accept) {
    // Draw the clipped line using your existing macro
    display.drawLine(x0, y0, x1, y1, color);
  }
}

// Use the actual drawing area size
#define DISPLAY_WIDTH_TERRAIN  640/2
#define DISPLAY_HEIGHT_TERRAIN 480/2

FLASHMEM void terrain_project(float ax, float ay, float az, float* bx, float* by)
{
  // Three‑point perspective, centered in 640×480 area
  *bx = ax / (p * ax + q * ay + r * az + 1) + ((DISPLAY_WIDTH / 2));
  *by = ay / (p * ax + q * ay + r * az + 1) + ((DISPLAY_HEIGHT / 2.2));


}
using namespace std;
int fly = 1;

namespace {   // local class: its methods can be placed in flash (FLASHMEM)
class Terrain {
public:
  int cols, rows;
  int scl = 29;                         // from speed optimisation
  int xoffset = DISPLAY_WIDTH_TERRAIN / 2;
  int octaves;
  float yy = 3.0;                        // adjust as needed to fill screen
  float ang = -0.045;


 FLASHMEM  void setup() {
    fly = 1;
    cols = DISPLAY_WIDTH_TERRAIN / scl;   // 640/32 = 20
    rows = DISPLAY_HEIGHT_TERRAIN / scl + 12; // 480/32+12 = 27
    octaves = 3;
  }


  FLASHMEM void draw(int yOffset)
  {
    float d_x1 = 0;
    float d_x2 = 0;
    float d_y1 = 0;
    float d_y2 = 0;
    int col;
    uint8_t z_shift = 0;
    for (int y = yOffset; y < rows; y++) {
      // darken at horizon a bit
      uint8_t brightness = screensaver_brightness;
      float factor = (y - yOffset) * 0.05;
      brightness *= min(factor, 1.0);

      for (int x = 0; x < cols + 4; x++) {
        for (uint8_t d = 0; d < 2; d++) {
          if (d == 0)
          {
            col = COLOR_BACKGROUND;
            z_shift = 1;
          }
          else
          {
            col = ColorHSV(screensaver_counthue, 254, brightness);
            z_shift = 0;
          }
          a1x = x * scl - xoffset;
          a1y = y * yy;
          a1z = PerlinNoise2((float)x, y - fly + z_shift, persistence, octaves);
          rotatex(&a1x, &a1y, &a1z, ang);
          terrain_project(a1x, a1y, a1z, &b1x, &b1y);
          d_x1 = b1x;
          d_y1 = b1y;
          a1x = (x + 1) * scl - xoffset;
          a1y = y * yy;
          a1z = PerlinNoise2((float)(x + 1), y - fly + z_shift, persistence, octaves);
          rotatex(&a1x, &a1y, &a1z, ang);
          terrain_project(a1x, a1y, a1z, &b1x, &b1y);
          d_x2 = b1x;
          d_y2 = b1y;
          drawlineClipped(d_x1, d_y1, d_x2, d_y2, col);
          a1y = y * yy + yy;
          a1z = PerlinNoise2((float)(x + 1), (y + 1 - fly + z_shift), persistence, octaves);
          rotatex(&a1x, &a1y, &a1z, ang);
          terrain_project(a1x, a1y, a1z, &b1x, &b1y);
          d_x1 = b1x;
          d_y1 = b1y;
          drawlineClipped(d_x1, d_y1, d_x2, d_y2, col);
        }
      }
      check_midi_devices();
    }
    fly = fly + 1;
  }
};
}  // namespace


Terrain terrain;
int yTerrainOffset = 0;

FLASHMEM void terrain_init()
{
  terrain.setup();
  if (rand() & 0x01) {
    yTerrainOffset = 3;
    splash_draw_header();
    splash_draw_D();
    splash_draw_X(1);
    splash_draw_reverseD();
  }
  else {
    yTerrainOffset = 0;
    draw_logo2(20);
  }
}
FLASHMEM void terrain_frame()
{
  terrain.draw(yTerrainOffset);
}


#else

FLASHMEM float PerlinNoise2(float x, float y, float persistance, int octaves)
{
  float frequency, amplitude;
  float total = 0.0;
  for (int i = 0; i <= octaves - 1; i++)
  {
    frequency = pow(2, i);
    amplitude = pow(persistence, i);
    total = total + InterpolatedNoise2(x * frequency, y * frequency) * amplitude;
  }
  return(total);
}

FLASHMEM void terrain_project(float ax, float ay, float az, float* bx, float* by)
{
  // three point perspective
  *bx = ax / (p * ax + q * ay + r * az + 1) + DISPLAY_WIDTH / 2;
  *by = ay / (p * ax + q * ay + r * az + 1) + 110;

}
using namespace std;
int fly = 1;

namespace {   // local class: its methods can be placed in flash (FLASHMEM)
class Terrain {
public:
  int cols, rows;
  int scl = 16;
  int xoffset = DISPLAY_WIDTH / 2 + scl * 2;
  int octaves;
  float yy = 3.0;
  float ang = -0.04;
 FLASHMEM  void setup()
  {
    // display.fillScreen(COLOR_BACKGROUND);
    fly = 1;
    cols = DISPLAY_WIDTH / scl;
    rows = DISPLAY_HEIGHT / scl + 7;
    //persistence affects the degree to which the "finer" noise is seen
    persistence = 0.25;
    //octaves are the number of "layers" of noise that get computed
    octaves = 3;
  }
  FLASHMEM void draw(int yOffset)
  {
    float d_x1 = 0;
    float d_x2 = 0;
    float d_y1 = 0;
    float d_y2 = 0;
    int col;
    uint8_t z_shift = 0;
    for (int y = yOffset; y < rows; y++) {
      // darken at horizon a bit
      uint8_t brightness = screensaver_brightness;
      float factor = (y - yOffset) * 0.05;
      brightness *= min(factor, 1.0);

      for (int x = 0; x < cols + 4; x++) {
        for (uint8_t d = 0; d < 2; d++) {
          if (d == 0)
          {
            col = COLOR_BACKGROUND;
            z_shift = 1;
          }
          else
          {
            col = ColorHSV(screensaver_counthue, 254, brightness);
            z_shift = 0;
          }
          a1x = x * scl - xoffset;
          a1y = y * yy;
          a1z = PerlinNoise2((float)x, y - fly + z_shift, persistence, octaves);
          rotatex(&a1x, &a1y, &a1z, ang);
          terrain_project(a1x, a1y, a1z, &b1x, &b1y);
          d_x1 = b1x;
          d_y1 = b1y;
          a1x = (x + 1) * scl - xoffset;
          a1y = y * yy;
          a1z = PerlinNoise2((float)(x + 1), y - fly + z_shift, persistence, octaves);
          rotatex(&a1x, &a1y, &a1z, ang);
          terrain_project(a1x, a1y, a1z, &b1x, &b1y);
          d_x2 = b1x;
          d_y2 = b1y;
          display.drawLine(d_x1, d_y1, d_x2, d_y2, col);
          a1y = y * yy + yy;
          a1z = PerlinNoise2((float)(x + 1), (y + 1 - fly + z_shift), persistence, octaves);
          rotatex(&a1x, &a1y, &a1z, ang);
          terrain_project(a1x, a1y, a1z, &b1x, &b1y);
          d_x1 = b1x;
          d_y1 = b1y;
          display.drawLine(d_x1, d_y1, d_x2, d_y2, col);
        }
      }
      check_midi_devices();
    }
    fly = fly + 1;
  }
};
}  // namespace

Terrain terrain;
int yTerrainOffset = 0;

FLASHMEM void terrain_init()
{
  terrain.setup();
  if (rand() & 0x01) {
    yTerrainOffset = 3;
    splash_draw_header();
    splash_draw_D();
    splash_draw_X(1);
    splash_draw_reverseD();
  }
  else {
    yTerrainOffset = 0;
    draw_logo2(20);
  }
}
FLASHMEM void terrain_frame()
{
  terrain.draw(yTerrainOffset);
}
#endif

namespace {   // local class: its methods can be placed in flash (FLASHMEM)
class PatternFlock {
public:

  Boid boids[boidCount];
  Boid predator;
  PVector wind;

  int flock_buffer_x[boidCount] = {};
  int flock_buffer_y[boidCount] = {};

  int predator_buffer_x = 0;
  int predator_buffer_y = 0;

  FLASHMEM void start() {
    for (int i = 0; i < boidCount; i++) {
      boids[i] = Boid(random(DISPLAY_WIDTH), random(DISPLAY_HEIGHT));
    }
    predator = Boid(random(DISPLAY_WIDTH), random(DISPLAY_HEIGHT));
    predator.maxforce *= 1.6666666;
    predator.maxspeed *= 1.1;
    predator.neighbordist = 25.0;
    predator.desiredseparation = 0.0;
  }

  unsigned int drawFrame() {
    bool applyWind = random(0, 255) > 250;
    if (applyWind) {
      wind.x = Boid::randomf();
      wind.y = Boid::randomf();
    }

    int col = ColorHSV(0, 0, screensaver_brightness);
    for (int i = 0; i < boidCount; i++) {
      Boid* boid = &boids[i];

      // flee from predator
      boid->repelForce(predator.location, 25);

      boid->run(boids);
      PVector location = boid->location;

      display.fillRect(flock_buffer_x[i], flock_buffer_y[i], 2, 2, COLOR_BACKGROUND);
      display.fillRect(location.x, location.y, 2, 2, col);

      flock_buffer_x[i] = location.x;
      flock_buffer_y[i] = location.y;

      if (applyWind) {
        boid->applyForce(wind);
        applyWind = false;
      }
    }

    predator.run(boids);
    PVector location = predator.location;
    display.fillCircle(predator_buffer_x, predator_buffer_y, 3, COLOR_BACKGROUND);
    display.fillCircle(location.x, location.y, 3, ColorHSV(screensaver_counthue, 255, screensaver_brightness));
    predator_buffer_x = location.x;
    predator_buffer_y = location.y;

    return 50;
  }
};
}  // namespace
#ifdef COMPILE_FOR_PSRAM
EXTMEM   // (RAM1 is short; PSRAM is not cleared at the start: start() and its constructor do)
#endif
PatternFlock flock_instance;

FLASHMEM void flock_init()
{
  flock_instance.start();
}
FLASHMEM void flock_frame()
{
  flock_instance.drawFrame();
}

namespace {   // local class: its methods can be placed in flash (FLASHMEM)
class GameOfLife {
private:
  uint16_t col = COLOR_SYSTEXT;
  uint8_t CELL_SIZE = 4; // Adjustable cell size
  uint16_t GRID_WIDTH;
  uint16_t GRID_HEIGHT;
  uint8_t** grid;
  uint8_t** newGrid;

public:
  GameOfLife(uint8_t cellSize = 4) : CELL_SIZE(cellSize) {
    GRID_WIDTH = DISPLAY_WIDTH / CELL_SIZE;
    GRID_HEIGHT = DISPLAY_HEIGHT / CELL_SIZE;

    // Allocate grid memory
    grid = new uint8_t * [GRID_WIDTH];
    newGrid = new uint8_t * [GRID_WIDTH];
    for (uint16_t x = 0; x < GRID_WIDTH; x++) {
      grid[x] = new uint8_t[GRID_HEIGHT];
      newGrid[x] = new uint8_t[GRID_HEIGHT];
    }
  }

  ~GameOfLife() {
    // Free memory
    for (uint16_t x = 0; x < GRID_WIDTH; x++) {
      delete[] grid[x];
      delete[] newGrid[x];
    }
    delete[] grid;
    delete[] newGrid;
  }

    FLASHMEM void gol_initialize() {
    randomSeed(analogRead(0));
      col = ColorHSV(screensaver_counthue, 254, 254);
    for (uint16_t x = 0; x < GRID_WIDTH; x++) {
      for (uint16_t y = 0; y < GRID_HEIGHT; y++) {
        // Random initialization - about 15% of cells alive
        grid[x][y] = (random(100) < 15) ? 1 : 0;
        drawCell(x, y, grid[x][y]);
      }
    }
  }

  FLASHMEM void update() {
  
    computeNextGeneration();
  }

  FLASHMEM void setCellSize(uint8_t size) {
    if (size < 2) size = 2;
    if (size > 20) size = 20;
    if (size != CELL_SIZE) {
      CELL_SIZE = size;
      resetGridDimensions();
      gol_initialize();
    }
  }

private:
  FLASHMEM void resetGridDimensions() {
    // Free old memory
    for (uint16_t x = 0; x < GRID_WIDTH; x++) {
      delete[] grid[x];
      delete[] newGrid[x];
    }
    delete[] grid;
    delete[] newGrid;

    // Calculate new dimensions
    GRID_WIDTH = DISPLAY_WIDTH / CELL_SIZE;
    GRID_HEIGHT = DISPLAY_HEIGHT / CELL_SIZE;

    // Allocate new memory
    grid = new uint8_t * [GRID_WIDTH];
    newGrid = new uint8_t * [GRID_WIDTH];
    for (uint16_t x = 0; x < GRID_WIDTH; x++) {
      grid[x] = new uint8_t[GRID_HEIGHT];
      newGrid[x] = new uint8_t[GRID_HEIGHT];
    }
  }

  FLASHMEM void computeNextGeneration() {
    // Compute next generation
    for (uint16_t x = 0; x < GRID_WIDTH; x++) {
      for (uint16_t y = 0; y < GRID_HEIGHT; y++) {
        uint8_t neighbors = countNeighbors(x, y);

        // Apply Conway's rules
        if (grid[x][y] == 1) {
          newGrid[x][y] = (neighbors == 2 || neighbors == 3) ? 1 : 0;
        }
        else {
          newGrid[x][y] = (neighbors == 3) ? 1 : 0;
        }
      }
    }

    // Copy new generation to current and update display
    for (uint16_t x = 0; x < GRID_WIDTH; x++) {
      for (uint16_t y = 0; y < GRID_HEIGHT; y++) {
        if (grid[x][y] != newGrid[x][y]) {
          grid[x][y] = newGrid[x][y];
          drawCell(x, y, grid[x][y]);
        }
      }
    }
  }

  FLASHMEM uint8_t countNeighbors(uint16_t x, uint16_t y) {
    uint8_t count = 0;
    for (int8_t i = -1; i <= 1; i++) {
      for (int8_t j = -1; j <= 1; j++) {
        if (i == 0 && j == 0) continue;

        int16_t nx = x + i;
        int16_t ny = y + j;

        // Wrap around the edges
        if (nx < 0) nx = GRID_WIDTH - 1;
        if (nx >= GRID_WIDTH) nx = 0;
        if (ny < 0) ny = GRID_HEIGHT - 1;
        if (ny >= GRID_HEIGHT) ny = 0;

        count += grid[nx][ny];
      }
    }
    return count;
  }

  FLASHMEM void drawCell(uint16_t x, uint16_t y, uint8_t state) {
    display.fillRect(x * CELL_SIZE, y * CELL_SIZE, CELL_SIZE, CELL_SIZE, state ? col : COLOR_BACKGROUND);
  }
};
}  // namespace

// Global instance
GameOfLife life;

FLASHMEM void gol_setup() {
  // Initialize your display here

  life.gol_initialize();
}

FLASHMEM void gol_loop() {
  life.update();
  delay(120); // Adjust speed as needed
}

//Connection Machine CM5
// Use bit-packed storage for exact same dimensions: 18 rows x 34 columns
constexpr uint16_t CM5_ROWS = 18, CM5_COLS = 34;
constexpr uint16_t CM5_WORDS = (CM5_ROWS * CM5_COLS + 31) / 32; // 612 bits -> 20 words
uint32_t ar_bits[CM5_WORDS] = { 0 };
uint8_t pixel;
uint8_t w = 16;
uint8_t spacer = 4;
#define RNUM_SEED 0xBAD
static uint16_t rnum = RNUM_SEED;

FLASHMEM static uint16_t get_random_bit(void)
{
#define X rnum
  uint16_t lfsr_bit = ((X >> 0) ^ (X >> 1) ^ (X >> 3) ^ (X >> 12)) & 1;
  uint16_t rand_bit = (X | (X >> 2)) & 1;
#undef X
  rnum = (lfsr_bit << 15) | (rnum >> 1);
  return rand_bit;
}

// Get pixel from bit-packed array 
FLASHMEM bool get_pixel(uint8_t i, uint8_t j) {
  uint16_t index = i * 34 + j;  // 34 columns like original
  uint8_t array_index = index / 32;
  uint8_t bit_index = index % 32;
  return (ar_bits[array_index] >> bit_index) & 1;
}

// Set pixel in bit-packed array 
FLASHMEM void set_pixel(uint8_t i, uint8_t j, bool state) {
  uint16_t index = i * 34 + j;  // 34 columns like original
  uint8_t array_index = index / 32;
  uint8_t bit_index = index % 32;

  if (state) {
    ar_bits[array_index] |= (1UL << bit_index);
  }
  else {
    ar_bits[array_index] &= ~(1UL << bit_index);
  }
}

FLASHMEM void paintCM5_I(int x, int y) {
  uint8_t i, j;
  uint8_t ledsize = 3;
  for (i = 0; i < w; i++) {
    for (j = 0; j < 32; j++) {
      bool pixel = get_pixel(i, j);
      if (j % 2 == 0) {
        if (pixel)
          display.fillRect(((w - i) * spacer) - spacer + x, j * spacer + y, ledsize, ledsize, RED);
        else
          display.fillRect(((w - i) * spacer) - spacer + x, j * spacer + y, ledsize, ledsize, COLOR_BACKGROUND);
      }
      else {
        if (pixel)
          display.fillRect(((i + 1) * spacer) - spacer + x, j * spacer + y, ledsize, ledsize, RED);
        else
          display.fillRect(((i + 1) * spacer) - spacer + x, j * spacer + y, ledsize, ledsize, COLOR_BACKGROUND);
      }
    }
  }
}

FLASHMEM void CM5_init() {
  display.fillScreen(COLOR_BACKGROUND);
  // Clear the bit array
  for (int i = 0; i < CM5_WORDS; i++) {
    ar_bits[i] = 0;
  }
}

FLASHMEM void CM5_frame_I() {
  uint16_t bit;

  for (int j = 32; j >= 0; j--) {
    bit = get_random_bit();
    if (bit == 0) {
      set_pixel(w, j, true);  // ar[w][j] = 1 where w=16
    }
    else {
      set_pixel(w, j, false); // ar[w][j] = 0
    }
  }

  // shifting logic
  for (int j = 0; j < 32; j++) {
    for (int i = 0; i < w + 1; i++) {
      bool pixel_val = get_pixel(i + 1, j);
      set_pixel(i, j, pixel_val);
    }
  }

  // drawing calls
  for (int xx = 0; xx < 3; xx++) {
    paintCM5_I((xx * 32) * spacer, spacer);
    paintCM5_I((xx * 32) * spacer, spacer * 32);
  }

  check_midi_devices();
  delay(100);
}

FLASHMEM void paintCM5_II(int x, int y) {
  uint8_t offset = DISPLAY_WIDTH / 2 - ((spacer * 2) * 9);
  uint8_t i, j;
  uint8_t ledsize = 6;

  for (i = 0; i < w; i++) {
    for (j = 0; j < 32; j++) {
      bool pixel = get_pixel(i, j);
      if (j % 2 == 0) {
        if (pixel)
          display.fillRect(offset + ((w - i) * spacer * 2) + x, (j * 3) * spacer + y, ledsize, ledsize, RED);
        else
          display.fillRect(offset + ((w - i) * spacer * 2) + x, (j * 3) * spacer + y, ledsize, ledsize, COLOR_BACKGROUND);
      }
      else {
        if (pixel)
          display.fillRect(offset + ((i + 1) * spacer * 2) + x, (j * 3) * spacer + y, ledsize, ledsize, RED);
        else
          display.fillRect(offset + ((i + 1) * spacer * 2) + x, (j * 3) * spacer + y, ledsize, ledsize, COLOR_BACKGROUND);
      }
    }
  }
}

FLASHMEM void CM5_frame_II() {
  uint16_t bit;

  for (int j = 32; j >= 0; j--) {
    bit = get_random_bit();
    if (bit == 0) {
      set_pixel(w, j, true);
    }
    else {
      set_pixel(w, j, false);
    }
  }

  // shifting logic
  for (int j = 0; j < 32; j++) {
    for (int i = 0; i < w + 1; i++) {
      bool pixel_val = get_pixel(i + 1, j);
      set_pixel(i, j, pixel_val);
    }
  }

  paintCM5_II(0, 2);
  delay(150);
  check_midi_devices();

}


#include <math.h>

// External declarations for global variables
extern bool remote_active;
extern void checkWebRemote();
// Assuming display is defined elsewhere with appropriate methods


#if defined RA_DISPLAY
uint8_t textcounter = 0;
#endif

#endif
