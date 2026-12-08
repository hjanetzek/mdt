/* =====================================================================
 *  new_ui.h - NEW_INTERFACE: track centred user interface
 *
 *  #included once, at the very end of UI.cpp (after midi_cc_mapping.h):
 *  it uses UI.cpp's globals and the parameter table of the MIDI mappings
 *  (SCC_PARAMS, scc_get / scc_set) to edit every instrument generically.
 *
 *  Nothing of the audio path is changed: the pages only read and write
 *  values that already exist (instrument parameters incl. their effect
 *  sends, sequencer track settings). Sequencer, instrument and system
 *  pages stay as they are and are opened from here.
 *
 *  Switched on / off in SYSTEM SETTINGS -> NEW TRACK INTERFACE
 *  (configuration.sys.new_interface). When it is off, the hooks below
 *  (ni_enabled, ni_page_active, ni_menu_redirect, ni_boot_jump, ni_pad)
 *  do nothing and the classic text menu works as before.
 *
 *  Views (one LCDML function, UI_func_ni_main):
 *    TRACKS  all 24 sequencer tracks as a vertical list (home)
 *    SEQ     the sequencer settings of every track as knob strips
 *    TRACK   sub page of the selected track: SOUND knobs, SEQ knobs,
 *            instrument picker, links to the full editors
 *    MENU    tiles for every page of the text menu (SETTINGS switches back)
 *
 *  Controls
 *    ENC R turn / arrows      select            ENC R push / A   open, edit
 *    ENC R hold / A hold      mute the track    ENC L turn        value
 *    ENC L push / B           back              START             play / stop
 *    touch: tap = select, tap again = open, drag on a knob = value
 * ===================================================================== */
#pragma once
#ifdef NEW_INTERFACE

#include "sequencer/unified_seq_ui.h"
#include "sequencer/unified_seq_input.h"
#include "sequencer/unified_sequencer.h"      // useq_open_page()

void useq_track_view_select_track();          // unified_seq_ui_views.cpp

/* =====================================================================
 *  THEME
 * ===================================================================== */
// The greys, darkest first: 0x0862, 0x18E4, 0x2966, 0x31C8.
// Linux / Circle builds: background 0x0862, the cards (touch controls and other
// elements) one step lighter.
// Teensy firmware: a black background and every grey one step darker, so the
// cards get 0x0862, their highlight 0x18E4 and the lines 0x2966.
#if defined(MDT_CIRCLE)
#define NI_BG      0x0862
#define NI_CARD    0x18E4
#define NI_CARD_HI 0x2966
#define NI_LINE    0x31C8
#else
#define NI_BG      0x0000
#define NI_CARD    0x0862
#define NI_CARD_HI 0x18E4
#define NI_LINE    0x2966
#endif
#define NI_DIM     0x73B0
#define NI_TXT     0xDF1D
#define NI_WHITE   0xFFFF
#define NI_RED     0xEAAB
#define NI_YEL     0xEE6C

static const uint16_t NI_ACCENT[8] PROGMEM = {
  0xED07, 0x5E3A, 0xAC5C, 0x7ED1, 0xE373, 0xE68D, 0x6CDC, 0xEBEC
};
FLASHMEM static uint16_t ni_accent(uint8_t t) { return NI_ACCENT[t & 7]; }

// blend two RGB565 colors, f = 0..16 (16 = all a)
FLASHMEM static uint16_t ni_mix(uint16_t a, uint16_t b, uint8_t f)
{
  const uint16_t r = (((a >> 11) & 31) * f + ((b >> 11) & 31) * (16 - f)) >> 4;
  const uint16_t g = (((a >> 5) & 63) * f + ((b >> 5) & 63) * (16 - f)) >> 4;
  const uint16_t bl = ((a & 31) * f + (b & 31) * (16 - f)) >> 4;
  return (uint16_t)((r << 11) | (g << 5) | bl);
}

/* =====================================================================
 *  LAYOUT
 * ===================================================================== */
enum : int16_t {
  NI_W = 320, NI_H = 240,
  NI_HDR_H = 18,
  NI_CONT_Y = 19,
  NI_HINT_Y = 228,
  NI_ROW_H = 52,             // track rows: 50 + 2 gap
  NI_ROWS = 4,
  NI_ID_X = 2, NI_ID_W = 84,
  NI_IN_X = 88, NI_IN_W = 116,
  NI_SQ_X = 206, NI_SQ_W = 100,
  NI_MT_X = 309,
  NI_GRID_Y = 94,
  NI_GRID_H = 134,           // NI_GRID_Y .. NI_HINT_Y - 1
  NI_MAX_PER_PAGE = 21       // the largest grid (3 x 7)
};

/* The knob grid of the track page. Two layouts, chosen at run time
 * (configuration.sys.ni_compact_grid, toggled by tapping the page number):
 *   [0] 2 rows x 6 knobs, 50 x 65 cells, scrollbar at the right
 *       (the original layout had 51 px cells and no scrollbar)
 *   [1] 3 rows x 7 knobs, 43 x 43 cells, scrollbar at the right
 * Another layout: add a line (cells and gaps must fit NI_W x NI_GRID_H,
 * cols * rows <= NI_MAX_PER_PAGE).                                       */
struct NiGridL {
  uint8_t cols, rows;
  int16_t cw, ch, gap;       // cell size, gap between cells
  int16_t kr, ky;            // knob radius, knob centre (from the cell top)
  int16_t ly, vy;            // label / value line (from the cell top)
  uint8_t lchars;            // label / value width in characters
  bool    sbar;              // scrollbar at the right edge
};
static const NiGridL NI_GRIDS[2] PROGMEM = {
  { 6, 2, 50, 65, 2, 15, 22, 42, 53, 8, true  },
  { 7, 3, 43, 43, 1,  9, 12, 24, 33, 7, true  },
};
FLASHMEM static const NiGridL& ni_gl() { return NI_GRIDS[configuration.sys.ni_compact_grid ? 1 : 0]; }
FLASHMEM static uint8_t ni_per_page() { return ni_gl().cols * ni_gl().rows; }
enum : int16_t { NI_GSB_X = 313, NI_GSB_W = 3 };   // grid scrollbar (compact layout)

/* =====================================================================
 *  DRAWING HELPERS (only primitives every display driver has)
 * ===================================================================== */
FLASHMEM static void ni_text_c(int16_t cx, int16_t y, const char* s, uint16_t fg, uint16_t bg, uint8_t chars)
{
  char buf[24];
  uint8_t len = (uint8_t)strlen(s);
  if (len > chars) len = chars;
  if (chars > sizeof(buf) - 1) chars = sizeof(buf) - 1;
  const uint8_t pad = (uint8_t)((chars - len) / 2);
  uint8_t n = 0;
  for (; n < pad; n++) buf[n] = ' ';
  for (uint8_t i = 0; i < len; i++) buf[n++] = s[i];
  while (n < chars) buf[n++] = ' ';
  buf[n] = 0;
  ug_text(cx - (int16_t)chars * 3, y, buf, fg, bg);
}

FLASHMEM static void ni_frame(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c, uint8_t thick = 1)
{
  for (uint8_t i = 0; i < thick; i++) ug_frame(x + i, y + i, w - 2 * i, h - 2 * i, c);
}

FLASHMEM static void ni_card(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t bg)
{
  ug_fill(x, y, w, h, bg);
  // cut the corners for a rounder look
  ug_fill(x, y, 1, 1, NI_BG);
  ug_fill(x + w - 1, y, 1, 1, NI_BG);
  ug_fill(x, y + h - 1, 1, 1, NI_BG);
  ug_fill(x + w - 1, y + h - 1, 1, 1, NI_BG);
}

/* --- retained drawing ---------------------------------------------------
 * Every element remembers what it shows on screen (text, colors, length,
 * knob state) and sends drawing commands only when that changes, so idle
 * frames, cursor moves and playback cost as few commands as possible (the
 * ESP display receives each command over a serial line).
 * After display.fillScreen() all caches are reset (ni_invalidate_all).    */
// a text remembers only a 32 bit fingerprint of what it shows (string and colors)
struct NiTxt { uint32_t h; };              // fingerprint of what is drawn; 0 = nothing (RAM1: 4 bytes)
struct NiCol { uint16_t c; bool ok; };
struct NiBar { int16_t v; uint16_t c, bg; bool ok; };

// fingerprint (FNV-1a) of a padded text and its colors; only spaces: the text color does not matter
FLASHMEM static uint32_t ni_txt_hash(const char* buf, uint8_t n, uint16_t fg, uint16_t bg)
{
  uint32_t h = 2166136261UL;
  bool blank = true;
  for (uint8_t i = 0; i < n; i++) {
    h = (h ^ (uint8_t)buf[i]) * 16777619UL;
    if (buf[i] != ' ') blank = false;
  }
  if (blank) fg = bg;
  h = (h ^ fg) * 16777619UL;
  h = (h ^ bg) * 16777619UL;
  return (h ^ n) * 16777619UL;
}

// text, padded to 'chars' (so a shorter text wipes the old one)
// returns true if it was drawn (the cache had something else)
FLASHMEM static bool ni_tx(NiTxt& k, int16_t x, int16_t y, const char* s, uint16_t fg, uint16_t bg,
  uint8_t chars, bool big = false)
{
  char buf[24];
  if (chars > sizeof(buf) - 1) chars = sizeof(buf) - 1;
  uint8_t n = 0;
  while (s[n] && n < chars) { buf[n] = s[n]; n++; }
  while (n < chars) buf[n++] = ' ';
  buf[n] = 0;
  uint32_t h = ni_txt_hash(buf, n, fg, bg);
  if (h == 0) h = 1;                              // 0 means "not drawn"
  if (k.h == h) return false;
  if (big) ug_text2(x, y, buf, fg, bg);
  else ug_text(x, y, buf, fg, bg);
  k.h = h;
  return true;
}

// centred in 'chars' columns around cx
FLASHMEM static bool ni_tx_c(NiTxt& k, int16_t cx, int16_t y, const char* s, uint16_t fg, uint16_t bg, uint8_t chars)
{
  char buf[24];
  if (chars > sizeof(buf) - 1) chars = sizeof(buf) - 1;
  uint8_t len = (uint8_t)strlen(s);
  if (len > chars) len = chars;
  const uint8_t pad = (uint8_t)((chars - len) / 2);
  uint8_t n = 0;
  for (; n < pad; n++) buf[n] = ' ';
  for (uint8_t i = 0; i < len; i++) buf[n++] = s[i];
  buf[n] = 0;
  return ni_tx(k, cx - (int16_t)chars * 3, y, buf, fg, bg, chars);
}

FLASHMEM static void ni_fill_c(NiCol& k, int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c)
{
  if (k.ok && k.c == c) return;
  ug_fill(x, y, w, h, c);
  k.c = c; k.ok = true;
}

FLASHMEM static void ni_frame_c(NiCol& k, int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c)
{
  if (k.ok && k.c == c) return;
  ni_frame(x, y, w, h, c);
  k.c = c; k.ok = true;
}

// bar filled from the left: only the part that changed is drawn
FLASHMEM static void ni_hbar_c(NiBar& k, int16_t x, int16_t y, int16_t w, int16_t h, int16_t v, uint16_t c, uint16_t bg)
{
  if (v < 0) v = 0;
  if (v > w) v = w;
  if (k.ok && k.c == c && k.bg == bg) {
    if (v == k.v) return;
    if (v > k.v) ug_fill(x + k.v, y, v - k.v, h, c);
    else ug_fill(x + v, y, k.v - v, h, bg);
  }
  else {
    if (v > 0) ug_fill(x, y, v, h, c);
    if (v < w) ug_fill(x + v, y, w - v, h, bg);
  }
  k.v = v; k.c = c; k.bg = bg; k.ok = true;
}

// bar filled from the bottom
FLASHMEM static void ni_vbar_c(NiBar& k, int16_t x, int16_t y, int16_t w, int16_t h, int16_t v, uint16_t c, uint16_t bg)
{
  if (v < 0) v = 0;
  if (v > h) v = h;
  if (k.ok && k.c == c && k.bg == bg) {
    if (v == k.v) return;
    if (v > k.v) ug_fill(x, y + h - v, w, v - k.v, c);
    else ug_fill(x, y + h - k.v, w, k.v - v, bg);
  }
  else {
    if (v < h) ug_fill(x, y, w, h - v, bg);
    if (v > 0) ug_fill(x, y + h - v, w, v, c);
  }
  k.v = v; k.c = c; k.bg = bg; k.ok = true;
}

/* --- knobs: anti-aliased, rendered per pixel ---------------------------
 * A knob is rendered into a small buffer: every pixel gets its exact
 * coverage of the track ring, the value arc (round caps), the body and the
 * pointer, blended over the card color. Only the pixels that differ from
 * what is on screen are sent: the knob remembers its last state, renders
 * that too and compares, so a value change sends just the moved arc end and
 * the pointer. The arc runs clockwise over 270 degrees from the lower left. */

// a over b, alpha 0..255 (RGB565)
FLASHMEM static uint16_t ni_blend(uint16_t a, uint16_t b, uint8_t al)
{
  if (al == 0) return b;
  if (al == 255) return a;
  const uint16_t ia = 255 - al;
  const uint16_t r = (((a >> 11) & 31) * al + ((b >> 11) & 31) * ia + 127) / 255;
  const uint16_t g = (((a >> 5) & 63) * al + ((b >> 5) & 63) * ia + 127) / 255;
  const uint16_t bl = ((a & 31) * al + (b & 31) * ia + 127) / 255;
  return (uint16_t)((r << 11) | (g << 5) | bl);
}

FLASHMEM static inline uint8_t ni_cov(float v)   // coverage 0..1 -> 0..255
{
  if (v <= 0.0f) return 0;
  if (v >= 1.0f) return 255;
  return (uint8_t)(v * 255.0f + 0.5f);
}

// an arc band [t0..t1] (degrees along the arc) with round caps
struct NiArc {
  float t0, t1, ex[2], ey[2];
  bool on;
};

FLASHMEM static void ni_arc_init(NiArc& a, float t0, float t1, float rm)
{
  a.t0 = t0; a.t1 = t1;
  a.on = (t1 - t0) >= 0.5f;
  for (uint8_t e = 0; e < 2; e++) {
    const float an = (225.0f - (e ? t1 : t0)) * 0.01745329f;
    a.ex[e] = cosf(an) * rm;
    a.ey[e] = -sinf(an) * rm;
  }
}

// coverage 0..1 of a pixel (distance d, position t along the arc)
FLASHMEM static float ni_arc_cov(const NiArc& a, float d, float t, float px, float py, float rm, float h)
{
  if (!a.on) return 0.0f;
  float c = 0.0f;
  if (t >= a.t0 && t <= a.t1) c = h - fabsf(d - rm) + 0.5f;
  for (uint8_t e = 0; e < 2; e++) {                 // caps: discs of radius h
    const float dx = px - a.ex[e], dy = py - a.ey[e];
    const float cc = h - sqrtf(dx * dx + dy * dy) + 0.5f;
    if (cc > c) c = cc;
  }
  return c < 0.0f ? 0.0f : (c > 1.0f ? 1.0f : c);
}

#define NI_KMAX 37                       // largest knob edge in pixels (radius up to 17)

/* Host builds of the port (MDT_CIRCLE + MDT_HOST: RG353V, Steam Deck, Vita ...)
 * show the 320 x 240 screen on a 640 x 480 canvas (ili9341emu.cpp). There the
 * gauges (knobs, step dots) are drawn at the canvas' native resolution through
 * CILI9341Emulator::WriteNative().
 * Teensy with an ESP display (ESP_DISPLAY): the ESP shows the screen at 2 x as
 * well, so a gauge is sent as one command (CMD_DRAW_NI_KNOB / CMD_DRAW_NI_DOT)
 * and the ESP renders it at its resolution with the same geometry.
 * The web remote (Teensy builds, remote_active) gets a gauge the same way: one
 * sysex render command (NI_REMOTE_KNOB / NI_REMOTE_DOT), rendered by the web
 * page at its canvas' resolution (pages: js/renderWEBGL.js). The display
 * itself (ILI9341, RA8875) draws it at 320 x 240 as before, those pixels are
 * not sent to the remote.                                                      */
#if defined(MDT_CIRCLE) && defined(MDT_HOST)
#define NI_NATIVE 1
// output pixels per logical pixel: 2 on the 640 x 480 canvas, 3.33 on the
// Steam Deck's 1066 x 800 (any canvas size, see ili9341emu.h)
#define NI_NSCALE (((float)CILI9341Emulator::NativeWidth / 320.0f) < ((float)CILI9341Emulator::NativeHeight / 240.0f) \
                   ? ((float)CILI9341Emulator::NativeWidth / 320.0f) : ((float)CILI9341Emulator::NativeHeight / 240.0f))
#define NI_NSCALE_MAX 5                  // row buffers: canvases up to 1600 x 1200
#else
#define NI_NSCALE 1.0f
#define NI_NSCALE_MAX 1
#endif

// what a knob shows on screen; st: 0 unknown, 1 only its background, 2 drawn
struct NiKnob { int16_t pm, cpm; uint16_t acc, body, bg; uint8_t r, st; };

// everything needed to render a knob, set up once; the pixels are rendered row by row
// (no image buffer: only two rows live on the stack while a knob is drawn)
struct NiKGeo {
  int16_t R, n;                         // R: logical half size, n: edge in output pixels
  float off;                            // output pixel i -> distance i - off from the centre
  float ro, h, rm, rb, ux, uy, p0, p1, pw;
  NiArc arcTrack, arcVal;
  uint16_t track, accent, body, bodyHi, bg;
};

// pm: value 0..1000; cpm: centre of a centred parameter (per mille, -1 = none);
// sc: output pixels per logical pixel (1; 2 on the 640 x 480 host canvas, 3.33 on 1066 x 800)
FLASHMEM static void ni_kgeo(NiKGeo& g, int16_t r, int16_t pm, int16_t cpm, uint16_t accent, uint16_t body, uint16_t bg,
  float sc = 1.0f)
{
  const float S = sc;
  g.R = r + 1;
  g.n = (int16_t)ceilf(S * (2 * g.R + 1) - 0.01f);
  g.off = S * (g.R + 0.5f) - 0.5f;                 // the centre of the logical centre pixel
  const float th = (r >= 13 ? 3.2f : 2.4f) * S;    // ring width
  g.ro = (float)r * S; g.h = th * 0.5f; g.rm = g.ro - g.h;
  g.rb = g.ro - th - (r >= 13 ? 2.6f : 2.0f) * S;  // body radius
  const float tv = 270.0f * pm / 1000.0f;
  float v0 = 0.0f, v1 = tv;
  if (cpm >= 0) {                                  // centred: fill from the centre
    const float tc = 270.0f * (cpm > 1000 ? 1000 : cpm) / 1000.0f;
    v0 = tv < tc ? tv : tc; v1 = tv < tc ? tc : tv;
  }
  ni_arc_init(g.arcTrack, 0.0f, 270.0f, g.rm);
  ni_arc_init(g.arcVal, v0, v1, g.rm);
  g.track = ni_mix(NI_LINE, bg, 12);               // neutral ring (the same for every track)
  g.accent = accent; g.body = body; g.bg = bg;
  g.bodyHi = ni_mix(NI_WHITE, body, 2);
  const float pa = (225.0f - tv) * 0.01745329f;    // pointer: from 30 % to the edge of the body
  g.ux = cosf(pa); g.uy = -sinf(pa);
  g.p0 = g.rb * 0.30f; g.p1 = g.rb - 1.2f * S; g.pw = (r >= 13 ? 1.05f : 0.85f) * S;
}

FLASHMEM static void ni_kgeo_row(const NiKGeo& g, int16_t j, uint16_t* row)
{
  const float py = (float)j - g.off;
  for (int16_t i = 0; i < g.n; i++) {
    const float px = (float)i - g.off;
    const float d = sqrtf(px * px + py * py);
    uint16_t c = g.bg;
    if (d < g.ro + 1.0f) {
      if (d > g.rm - g.h - 1.0f) {                  // ring: track and value
        float t = 225.0f - atan2f(-py, px) * 57.29578f;
        while (t < 0.0f) t += 360.0f;
        while (t >= 360.0f) t -= 360.0f;
        if (t > 315.0f) t -= 360.0f;                // just before the start: negative
        c = ni_blend(g.track, c, ni_cov(ni_arc_cov(g.arcTrack, d, t, px, py, g.rm, g.h)));
        c = ni_blend(g.accent, c, ni_cov(ni_arc_cov(g.arcVal, d, t, px, py, g.rm, g.h)));
      }
      const float cb = g.rb - d + 0.5f;             // body, a little lighter at the top
      if (cb > 0.0f) {
        const uint8_t gr = (uint8_t)constrain((int)(8 - (py + g.rb) * 8.0f / (2.0f * g.rb)), 0, 8);
        c = ni_blend(ni_mix(g.bodyHi, g.body, gr), c, ni_cov(cb));
      }
      if (d < g.rb + 1.0f) {                        // pointer (a capsule)
        float sp = px * g.ux + py * g.uy;
        if (sp < g.p0) sp = g.p0;
        if (sp > g.p1) sp = g.p1;
        const float qx = px - g.ux * sp, qy = py - g.uy * sp;
        const float cp = g.pw - sqrtf(qx * qx + qy * qy) + 0.5f;
        if (cp > 0.0f) c = ni_blend(NI_WHITE, c, ni_cov(cp));
      }
    }
    row[i] = c;
  }
}

#ifndef NI_NATIVE
// ---- the web remote: a gauge as one sysex render command ----
// The page (js/renderWEBGL.js) renders it with this geometry (ni_kgeo,
// ni_kgeo_row) at its canvas' resolution. Values: two 7 bit bytes each
// (fillSysexData), colors RGB565 in three 7 bit bytes.
#define NI_REMOTE_KNOB 100   // cx, cy, r, pm, cpm + 1 (0 = none), track, accent, body, bodyHi, bg
#define NI_REMOTE_DOT  101   // x, y (the 3 x 3 cell), color, bg

FLASHMEM static void ni_remote_color(uint8_t* p, uint16_t c)
{
  p[0] = (c >> 14) & 0x7F;
  p[1] = (c >> 7) & 0x7F;
  p[2] = c & 0x7F;
}

FLASHMEM static void ni_remote_knob(int16_t cx, int16_t cy, int16_t r, int16_t pm, int16_t cpm, const NiKGeo& g)
{
  uint8_t p[10 + 5 * 3];
  display.fillSysexData(p, 5, (int)cx, (int)cy, (int)r, (int)pm, (int)(cpm + 1));
  ni_remote_color(p + 10, g.track);
  ni_remote_color(p + 13, g.accent);
  ni_remote_color(p + 16, g.body);
  ni_remote_color(p + 19, g.bodyHi);
  ni_remote_color(p + 22, g.bg);
  display.sendSysEx(NI_REMOTE_KNOB, sizeof(p), p, true);
}

FLASHMEM static void ni_remote_dot(int16_t x, int16_t y, uint16_t col, uint16_t bg)
{
  uint8_t p[4 + 2 * 3];
  display.fillSysexData(p, 2, (int)x, (int)y);
  ni_remote_color(p + 4, col);
  ni_remote_color(p + 7, bg);
  display.sendSysEx(NI_REMOTE_DOT, sizeof(p), p, true);
}
#endif

FLASHMEM static void ni_knob(NiKnob& k, int16_t cx, int16_t cy, int16_t r, int16_t pm, int16_t cpm,
  uint16_t accent, uint16_t body, uint16_t bg)
{
  if (pm < 0) pm = 0;
  if (pm > 1000) pm = 1000;
  if (r > (NI_KMAX - 3) / 2) r = (NI_KMAX - 3) / 2;
  if (k.st == 2 && k.r == r && k.pm == pm && k.cpm == cpm && k.acc == accent && k.body == body && k.bg == bg)
    return;                                         // unchanged
  NiKGeo gn, go;
  ni_kgeo(gn, r, pm, cpm, accent, body, bg, NI_NSCALE);
#if defined(ESP_DISPLAY)
  checkWebRemote();
  display.drawESPKnob(cx, cy, (uint8_t)r, pm, cpm, gn.track, gn.accent, gn.body, gn.bodyHi, gn.bg);
  if (display.console && remote_active)             // the web remote renders it itself
    ni_remote_knob(cx, cy, r, pm, cpm, gn);
  display.console = false;
  k.pm = pm; k.cpm = cpm; k.acc = accent; k.body = body; k.bg = bg; k.r = (uint8_t)r; k.st = 2;
  return;
#endif
#ifndef NI_NATIVE
  // the web remote renders the knob itself; the pixels below go only to the display
  checkWebRemote();
  const bool remote_was = remote_active;
  if (display.console && remote_active) {
    ni_remote_knob(cx, cy, r, pm, cpm, gn);
    remote_active = false;                          // ug_fill() would send them to the remote too
  }
  display.console = false;
#endif
  // what is on screen now: 2 = the old knob, 1 = plain background, 0 = unknown
  uint8_t base = 0;
  if (k.st == 2 && k.r == r) { ni_kgeo(go, r, k.pm, k.cpm, k.acc, k.body, k.bg, NI_NSCALE); base = 2; }
  else if (k.st == 1 && k.bg == bg) base = 1;
  const int16_t R = gn.R, n = gn.n;
  uint16_t row[NI_KMAX * NI_NSCALE_MAX], old[NI_KMAX * NI_NSCALE_MAX];
#ifdef NI_NATIVE
  // host canvas: every native row from its first to its last changed pixel
  CILI9341Emulator* emu = CILI9341Emulator::Get();
  const int nx0 = emu->NativeX(cx - R), ny0 = emu->NativeY(cy - R);
  for (int16_t j = 0; j < n; j++) {
    ni_kgeo_row(gn, j, row);
    if (base == 2) ni_kgeo_row(go, j, old);
    int16_t a = -1, b = -1;
    for (int16_t m = 0; m < n; m++) {
      const bool ch = base == 0 || (base == 1 ? row[m] != bg : row[m] != old[m]);
      if (ch) { if (a < 0) a = m; b = m; }
    }
    if (a >= 0) emu->WriteNative(nx0 + a, ny0 + j, row + a, (unsigned)(b - a + 1), 0, 0, NI_W, NI_H);
  }
  k.pm = pm; k.cpm = cpm; k.acc = accent; k.body = body; k.bg = bg; k.r = (uint8_t)r; k.st = 2;
  return;
#endif
  for (int16_t j = 0; j < n; j++) {
    ni_kgeo_row(gn, j, row);
    if (base == 2) ni_kgeo_row(go, j, old);
    int16_t i = 0;
    while (i < n) {
      int16_t e = i + 1;
      while (e < n && row[e] == row[i]) e++;
      // inside a run of one color: send only from the first to the last changed pixel
      int16_t a = -1, b = -1;
      for (int16_t m = i; m < e; m++) {
        const bool ch = base == 0 || (base == 1 ? row[m] != bg : row[m] != old[m]);
        if (ch) { if (a < 0) a = m; b = m; }
      }
      if (a >= 0) ug_fill(cx - R + a, cy - R + j, b - a + 1, 1, row[i]);
      i = e;
    }
  }
#ifndef NI_NATIVE
  remote_active = remote_was;
  display.console = false;
#endif
  k.pm = pm; k.cpm = cpm; k.acc = accent; k.body = body; k.bg = bg; k.r = (uint8_t)r; k.st = 2;
}

// a step dot (3 x 3 logical pixels at x, y): a square, on the host canvas an anti-aliased disc
FLASHMEM static void ni_dot(int16_t x, int16_t y, uint16_t col, uint16_t bg)
{
#ifdef NI_NATIVE
  CILI9341Emulator* emu = CILI9341Emulator::Get();
  // the dot fills its 3 x 3 logical cell exactly (6 x 6 at 2x; 10 or 11 at 3.33x)
  const int nx0 = emu->NativeX(x), ny0 = emu->NativeY(y);
  const int16_t nw = (int16_t)(emu->NativeX(x + 3) - nx0), nh = (int16_t)(emu->NativeY(y + 3) - ny0);
  const float cx = nw * 0.5f, cy = nh * 0.5f, rad = 1.35f * NI_NSCALE;
  uint16_t row[3 * NI_NSCALE_MAX + 1];
  if (nw <= 0 || nh <= 0 || nw > 3 * NI_NSCALE_MAX + 1) return;
  for (int16_t j = 0; j < nh; j++) {
    for (int16_t i = 0; i < nw; i++) {
      const float dx = i + 0.5f - cx, dy = j + 0.5f - cy;
      row[i] = ni_blend(col, bg, ni_cov(rad - sqrtf(dx * dx + dy * dy) + 0.5f));
    }
    emu->WriteNative(nx0, ny0 + j, row, (unsigned)nw, 0, 0, NI_W, NI_H);
  }
#elif defined(ESP_DISPLAY)
  checkWebRemote();
  display.drawESPDot(x, y, col, bg);
  if (display.console && remote_active)             // the web remote renders it itself
    ni_remote_dot(x, y, col, bg);
  display.console = false;
#else
  // the web remote renders the dot itself; the square goes only to the display
  checkWebRemote();
  if (display.console && remote_active) {
    ni_remote_dot(x, y, col, bg);
    remote_active = false;                          // ug_fill() would send it to the remote too
    ug_fill(x, y, 3, 3, col);
    remote_active = true;
  }
  else
    ug_fill(x, y, 3, 3, col);
  display.console = false;
#endif
}

/* =====================================================================
 *  STATE
 * ===================================================================== */
enum : uint8_t { NV_TRACKS = 0, NV_SEQ, NV_TRACK, NV_MENU };
enum : uint8_t { NT_TRACKS = 0, NT_SEQ, NT_MIXER, NT_MASTER, NT_SONG, NT_MENU, NT_COUNT };

// set by lcdml_menu_control() (ni_pad) when a gamepad / button direction made the event
static uint8_t  ni_pad_dir = NI_DIR_NONE;
static uint32_t ni_pad_ms = 0;
static bool     ni_ready = false;          // setup() is done: the menu may redirect

static uint8_t ni_view = NV_TRACKS;
static uint8_t ni_track = 0;          // selected sequencer track 0..23
static uint8_t ni_scroll = 0;         // first visible track row
static uint8_t ni_col = 1;            // TRACKS: 0 id, 1 instrument, 2 sequence
static uint8_t ni_scol = 1;           // SEQ: 0 id, 1..6 knobs
static bool    ni_tabs = false;       // header tabs have the focus
static uint8_t ni_tabcur = NT_TRACKS;
static bool    ni_full = true;        // full redraw pending
static bool    ni_open = false;       // the page is shown

// track page
static uint8_t ni_tsub = 0;           // 0 SOUND, 1 SEQ
static bool    ni_tbar = false;       // focus on the sub tab bar
static uint8_t ni_tbarcur = 0;        // 0 SOUND 1 SEQ 2 action A 3 action B
static uint8_t ni_tcur = 0;           // knob index (all pages)
static uint8_t ni_drum_sub = 0;       // sample slot of the drum kit
static uint8_t ni_sdrum_sub = 0;      // key of the synth drums

// instrument picker
static bool    ni_pk = false;
static uint8_t ni_pkcat = 0, ni_pkcur = 0;

// menu
static uint8_t ni_mcur = 0;

// message in the hint line
static char     ni_msgbuf[40];
static uint32_t ni_msg_until = 0;
static bool     ni_msg_new = false;          // a message waits to be drawn

FLASHMEM static void ni_msg(const char* m)
{
  strlcpy(ni_msgbuf, m, sizeof(ni_msgbuf));
  ni_msg_until = millis() + 1800;
  ni_msg_new = true;
}

FLASHMEM static uint8_t ni_take_dir()
{
  const uint8_t d = ni_pad_dir;
  ni_pad_dir = NI_DIR_NONE;
  if (d != NI_DIR_NONE && millis() - ni_pad_ms > 250) return NI_DIR_NONE;
  return d;
}

/* =====================================================================
 *  TRACK HELPERS
 * ===================================================================== */
FLASHMEM static UseqTrack& ni_trk(uint8_t t) { return useqStore.track(t); }

FLASHMEM static void ni_trk_label(uint8_t t, char* b)
{
  if (useq_is_live_track(t)) sprintf(b, PSTR("L%u"), (unsigned)(t - USEQ_LIVE_FIRST + 1));
  else sprintf(b, PSTR("%u"), (unsigned)(t + 1));
}

// instrument code of an internal track, USEQ_NONE for MIDI / CV
FLASHMEM static uint8_t ni_trk_ins(uint8_t t)
{
  const UseqTrack& k = ni_trk(t);
  return k.device == USEQ_DEV_INTERNAL ? k.instrument : USEQ_NONE;
}

FLASHMEM static bool ni_trk_kit(uint8_t t) { return useq_dest_is_kit(useq_track_dest(ni_trk(t))); }

FLASHMEM static void ni_trk_name(uint8_t t, char* b, uint8_t n)
{
  const UseqTrack& k = ni_trk(t);
  if (k.device == USEQ_DEV_INTERNAL) strlcpy(b, useq_instrument_name(k.instrument), n);
  else strlcpy(b, useq_device_name(k.device), n);
}

FLASHMEM static const char* ni_ins_desc(uint8_t ins)
{
  switch (ins) {
  case USEQ_INS_DX1: case USEQ_INS_DX2: case USEQ_INS_DX3: case USEQ_INS_DX4: return PSTR("FM 6-OP");
  case USEQ_INS_EPIANO: return PSTR("E-PIANO");
  case USEQ_INS_MSYNTH1: case USEQ_INS_MSYNTH2: return PSTR("VA MONO");
  case USEQ_INS_BRAIDS: return PSTR("MACRO OSC");
  case USEQ_INS_TRIO: case USEQ_INS_TRIO2: return PSTR("3-OSC POLY");
  case USEQ_INS_ANALOG: case USEQ_INS_ANALOG2: return PSTR("ANALOG POLY");
  case USEQ_INS_GRANULAR: return PSTR("GRANULAR");
  case USEQ_INS_DRUM: return PSTR("SAMPLE KIT");
  case USEQ_INS_SYNTHDRUMS: return PSTR("SYNTH KIT");
  case USEQ_INS_SLICES: return PSTR("SLICED LOOP");
  case USEQ_INS_MSP1: case USEQ_INS_MSP2: return PSTR("MULTISAMPLE");
  }
  return PSTR("");
}

// voice / preset / sample name of the track's instrument
FLASHMEM static void ni_trk_sub(uint8_t t, char* b, uint8_t n)
{
  const UseqTrack& k = ni_trk(t);
  b[0] = 0;
  if (k.device != USEQ_DEV_INTERNAL) {
    if (k.device == USEQ_DEV_CV) strlcpy(b, PSTR("CV / GATE OUT"), n);
    else snprintf(b, n, PSTR("MIDI CHANNEL %u"), (unsigned)k.channel);
    return;
  }
  switch (k.instrument) {
  case USEQ_INS_DX1: case USEQ_INS_DX2: case USEQ_INS_DX3: case USEQ_INS_DX4: {
    const uint8_t i = k.instrument - USEQ_INS_DX1;
    if (i < NUM_DEXED) {
      char bn[BANK_NAME_LEN], vn[VOICE_NAME_LEN];
      strlcpy(bn, g_bank_name[i], sizeof bn);
      strlcpy(vn, g_voice_name[i], sizeof vn);
      string_trim(bn);
      string_trim(vn);
      strlcpy(b, bn, n);                          // bank / voice (numbers: the knobs)
      strlcat(b, PSTR(" / "), n);
      strlcat(b, vn, n);
    }
    break;
  }
  case USEQ_INS_TRIO:    strlcpy(b, trio_osc[0].name, n); break;
  case USEQ_INS_TRIO2:   strlcpy(b, trio_osc[1].name, n); break;
  case USEQ_INS_ANALOG:  strlcpy(b, analog_osc[0].name, n); break;
  case USEQ_INS_ANALOG2: strlcpy(b, analog_osc[1].name, n); break;
  case USEQ_INS_BRAIDS:  strlcpy(b, braids_osc.name, n); break;
  case USEQ_INS_MSP1:    strlcpy(b, msp[0].name, n); break;
  case USEQ_INS_MSP2:    strlcpy(b, msp[1].name, n); break;
  default: break;
  }
  string_trim(b);
  if (!b[0]) strlcpy(b, ni_ins_desc(k.instrument), n);
}

// the pattern a track plays now (or would play first), USEQ_NONE if none
FLASHMEM static uint8_t ni_trk_pattern(uint8_t t, int16_t& step)
{
  step = -1;
  if (useq_running()) {
    const UseqTrackPos p = useqEngine.trackPos(t);
    if (p.pattern != USEQ_NONE) { step = p.step; return p.pattern; }
  }
  const UseqTrack& k = ni_trk(t);
  if (k.mode == USEQ_TRACK_LIVE) return k.livePattern;
  if (k.mode == USEQ_TRACK_TAPE) return USEQ_NONE;
  const uint16_t len = useqStore.songLength();
  for (uint16_t r = 0; r < len && r < USEQ_SONG_ROWS; r++) {
    const uint8_t c = useqStore.songCell((uint8_t)r, t);
    if (c == USEQ_NONE) continue;
    const uint8_t p = useqStore.chain(c).slot[0].pattern;
    if (p != USEQ_NONE) return p;
  }
  return USEQ_NONE;
}

FLASHMEM static uint8_t ni_trk_chain(uint8_t t)
{
  if (useq_running()) {
    const UseqTrackPos p = useqEngine.trackPos(t);
    if (p.chain != USEQ_NONE) return p.chain;
  }
  const uint16_t len = useqStore.songLength();
  for (uint16_t r = 0; r < len && r < USEQ_SONG_ROWS; r++) {
    const uint8_t c = useqStore.songCell((uint8_t)r, t);
    if (c != USEQ_NONE) return c;
  }
  return USEQ_NONE;
}

FLASHMEM static bool ni_step_has_notes(uint8_t p, uint8_t step)
{
  uint16_t first;
  return useqStore.stepNotes(p, step, first) > 0;
}

FLASHMEM static void ni_toggle_mute(uint8_t t)
{
  const bool m = (ni_trk(t).flags & USEQ_TRK_MUTE) != 0;
  useqEngine.requestMute(t, !m, USEQ_MUTE_NOW);
  char b[24], l[4];
  ni_trk_label(t, l);
  snprintf(b, sizeof b, PSTR("TRACK %s %s"), l, m ? PSTR("UNMUTED") : PSTR("MUTED"));
  ni_msg(b);
}

/* =====================================================================
 *  PARAMETER MODEL
 *  A knob is one of: an instrument parameter of SCC_PARAMS (with the
 *  instance / key / sample), a sequencer track setting, or the selector
 *  of the drum sample / synth drum key the other knobs edit.
 * ===================================================================== */
enum : uint8_t { NP_SCC = 0, NP_TRK, NP_SUB, NP_PRESET, NP_INS };


struct NiParam {
  uint8_t kind;
  uint8_t a;       // SCC: table index   TRK: field   SUB: SCC_I_DRUMS / SCC_I_SDRUMS
  uint8_t b;       // SCC: instance / key / sample
};

/* Presets (NP_PRESET, a = which, b = instance): loaded with the same
 * functions as the classic pages (voice select, Braids page).            */
enum : uint8_t { PR_DX_BANK = 0, PR_DX_VOICE, PR_BRAIDS, PR_DX_FAV, PR_DX_BROWSE };

/* Dexed favourites: the same files as the voice select page
 * (/DEXED/<pool>/FAVCFG/<bank>/<voice>.fav, a bank folder only while it
 * holds favourites) and the same global browse setting
 * (configuration.sys.favorites: 0 all, 1 favourites only, 2 non-favourites,
 * 3 random non-favourite). The classic functions also draw on the classic
 * screen (icon, touch buttons, "SEARCH"), so these are the new interface's
 * own versions; check_favorite() / quick_check_favorites_in_bank() only
 * read and are used directly.                                             */
static struct { uint8_t pool, bank, voice; bool fav, ok; } ni_favc;

// whether the voice an instance plays is a favourite (cached: no SD access every frame)
FLASHMEM static bool ni_is_fav(uint8_t inst)
{
  const uint8_t p = configuration.dexed[inst].pool, b = configuration.dexed[inst].bank, v = configuration.dexed[inst].voice;
  if (!ni_favc.ok || ni_favc.pool != p || ni_favc.bank != b || ni_favc.voice != v) {
    ni_favc.pool = p; ni_favc.bank = b; ni_favc.voice = v;
    ni_favc.fav = check_favorite(p, b, v, inst);
    ni_favc.ok = true;
  }
  return ni_favc.fav;
}

// mark / unmark the voice of an instance as favourite (as save_favorite(), without drawing)
FLASHMEM static void ni_fav_toggle(uint8_t inst)
{
  if (sd_card_internal == 0) return;
  const uint8_t p = configuration.dexed[inst].pool < DEXED_POOLS ? configuration.dexed[inst].pool : DEXED_POOLS - 1;
  const uint8_t b = configuration.dexed[inst].bank < MAX_BANKS ? configuration.dexed[inst].bank : MAX_BANKS - 1;
  const uint8_t v = configuration.dexed[inst].voice < MAX_VOICES ? configuration.dexed[inst].voice : MAX_VOICES - 1;
  char f[CONFIG_FILENAME_LEN], dir[CONFIG_FILENAME_LEN];
  snprintf_P(f, sizeof(f), PSTR("/%s/%d/%s/%d/%d.fav"), DEXED_CONFIG_PATH, p, FAV_CONFIG_PATH, b, v);
  snprintf_P(dir, sizeof(dir), PSTR("/%s/%d/%s/%d"), DEXED_CONFIG_PATH, p, FAV_CONFIG_PATH, b);
  if (!SD.exists(f)) {
    if (!SD.exists(dir)) SD.mkdir(dir);
    File fav = SD.open(f, FILE_WRITE);
    fav.close();
  }
  else {
    SD.remove(f);
    uint8_t count = 0;                                  // the last one: remove the bank folder
    for (uint8_t i = 0; i < MAX_VOICES && count == 0; i++) {
      snprintf_P(f, sizeof(f), PSTR("/%s/%d/%s/%d/%d.fav"), DEXED_CONFIG_PATH, p, FAV_CONFIG_PATH, b, i);
      if (SD.exists(f)) count++;
    }
    if (count == 0) SD.rmdir(dir);
  }
  ni_favc.ok = false;
}

// the next / previous voice the browse setting allows; false: none found
FLASHMEM static bool ni_fav_step(uint8_t inst, int8_t dir, int16_t& bank, int16_t& voice)
{
  const uint8_t pool = configuration.dexed[inst].pool;
  const uint8_t mode = configuration.sys.favorites;
  if (mode == 3) {                                      // random non-favourite
    for (uint8_t n = 0; n < 100; n++) {
      const int16_t b = random(MAX_BANKS), v = random(MAX_VOICES);
      if (!check_favorite(pool, b, v, inst)) { bank = b; voice = v; return true; }
    }
    return false;
  }
  const int32_t total = (int32_t)MAX_BANKS * MAX_VOICES;
  const int32_t pos = (int32_t)bank * MAX_VOICES + voice;
  int16_t lastBank = -1;
  bool bankHas = true;
  uint16_t checks = 0;
  for (int32_t n = 1; n < total; n++) {
    const int32_t q = ((pos + dir * n) % total + total) % total;
    const int16_t b = (int16_t)(q / MAX_VOICES), v = (int16_t)(q % MAX_VOICES);
    if (mode == 1) {
      if (b != lastBank) { lastBank = b; bankHas = quick_check_favorites_in_bank(pool, b, inst); }
      if (!bankHas) { n += dir > 0 ? (MAX_VOICES - 1 - v) : v; continue; }   // skip the whole bank
      if (check_favorite(pool, b, v, inst)) { bank = b; voice = v; return true; }
    }
    else {                                              // non-favourites
      if (!check_favorite(pool, b, v, inst)) { bank = b; voice = v; return true; }
      if (++checks > 170) return false;
    }
  }
  return false;
}

extern uint8_t braids_presetno;           // UI.cpp (Braids page)
extern bool load_sd_braids_json(uint8_t number, uint8_t braidsmode);

// whether a Braids preset slot holds a patch (cached: the SD card is not read every frame)
static int16_t ni_br_checked = -1;
static bool    ni_br_exists = false;
FLASHMEM static bool ni_braids_exists(uint8_t n)
{
  if (ni_br_checked != n) { ni_br_checked = n; ni_br_exists = check_sd_braids_patch_exists(n); }
  return ni_br_exists;
}

FLASHMEM static int16_t ni_pr_get(const NiParam& p)
{
  switch (p.a) {
  case PR_DX_BANK:  return configuration.dexed[p.b].bank;
  case PR_DX_VOICE: return configuration.dexed[p.b].voice;
  case PR_DX_FAV:   return ni_is_fav(p.b) ? 1 : 0;
  case PR_DX_BROWSE: return configuration.sys.favorites;
  default:          return braids_presetno;
  }
}

// load a preset; v may run past the voices of a bank (the next / previous bank, as the voice select page)
FLASHMEM static bool ni_pr_set(const NiParam& p, int16_t v)
{
  switch (p.a) {
  case PR_DX_FAV:
    if ((v != 0) == ni_is_fav(p.b)) return false;
    ni_fav_toggle(p.b);
    ni_msg(ni_is_fav(p.b) ? PSTR("VOICE ADDED TO FAVORITES") : PSTR("VOICE REMOVED FROM FAVORITES"));
    return true;
  case PR_DX_BROWSE:
    v = constrain(v, (int16_t)0, (int16_t)3);
    if (v == configuration.sys.favorites) return false;
    configuration.sys.favorites = (uint8_t)v;
    save_sys_flag = true;                         // stored like the FAVORITES page does
    save_sys = 0;
    return true;
  case PR_DX_BANK:
  case PR_DX_VOICE: {
    int16_t bank = configuration.dexed[p.b].bank, voice = configuration.dexed[p.b].voice;
    if (configuration.sys.favorites != 0) {
      // a favourites mode is active: BANK and VOICE both jump to the next / previous
      // matching voice (as the voice select page: UI_func_voice_select_loop())
      const int8_t dir = (p.a == PR_DX_BANK) ? (v > bank ? 1 : -1) : (v > voice ? 1 : -1);
      if (!ni_fav_step(p.b, dir, bank, voice)) { ni_msg(PSTR("NO MATCHING VOICE")); return false; }
    }
    else if (p.a == PR_DX_BANK) bank = constrain(v, (int16_t)0, (int16_t)(MAX_BANKS - 1));
    else {
      voice = v;
      if (voice < 0) { if (bank > 0) { bank--; voice = MAX_VOICES - 1; } else voice = 0; }
      else if (voice >= MAX_VOICES) { if (bank + 1 < MAX_BANKS) { bank++; voice = 0; } else voice = MAX_VOICES - 1; }
    }
    if (bank == configuration.dexed[p.b].bank && voice == configuration.dexed[p.b].voice) return false;
    configuration.dexed[p.b].bank = (uint8_t)bank;
    configuration.dexed[p.b].voice = (uint8_t)voice;
    load_sd_voice(configuration.dexed[p.b].pool, configuration.dexed[p.b].bank, configuration.dexed[p.b].voice, p.b);
    reset_live_modifiers();
    return true;
  }
  default:
    v = constrain(v, (int16_t)0, (int16_t)99);
    if (v == braids_presetno) return false;
    braids_presetno = (uint8_t)v;
    if (ni_braids_exists(braids_presetno)) load_sd_braids_json(braids_presetno, 1);
    return true;
  }
}


/* =====================================================================
 *  INSTRUMENT SETTINGS (NP_INS, a = field, b = instance / MIDI row)
 *  Settings of the classic instrument pages that are not in the MIDI
 *  mapping table (SCC_PARAMS): MIDI channel, Dexed pool, note range,
 *  polyphony, controllers ... They are written and applied the same way
 *  as the classic pages do (UI_func_dexed_setup, UI_func_dexed_controllers,
 *  UI_func_midi_channels, the voice select page's pool field).
 * ===================================================================== */
enum : uint8_t {
  IF_MIDICH = 0,                                     // b = row of the MIDI CHANNELS page
  IF_DX_POOL, IF_DX_POLY, IF_DX_LOWN, IF_DX_HIGHN, IF_DX_NREF,
  IF_DX_PBR, IF_DX_PBS,
  IF_DX_MWR, IF_DX_MWA, IF_DX_MWM,
  IF_DX_FCR, IF_DX_FCA, IF_DX_FCM,
  IF_DX_BCR, IF_DX_BCA, IF_DX_BCM,
  IF_DX_ATR, IF_DX_ATA, IF_DX_ATM,
  IF_EP_LOWN, IF_EP_HIGHN,
  IF_MS_NZTRIG,                                      // b = MicroSynth instance
  IF_MSP_VOL,                                        // b = multisample instance
  IF_DRM_VGRP,                                       // b = drum sample slot
  IF_DRM_MVOL,                                       // drums main volume
  IF_GR_SAMPLE,                                      // granular sample
  IF_COUNT
};

struct NiInsField { char label[9]; int16_t lo, hi; };
static const NiInsField NI_IF[IF_COUNT] PROGMEM = {
  { "MIDI CH",  0, MIDI_CHANNEL_OFF },               // 0 OMNI, 1..16, 17 OFF
  { "POOL",     0, DEXED_POOLS - 1 },
  { "POLYPH",   POLYPHONY_MIN, POLYPHONY_MAX },
  { "LO NOTE",  INSTANCE_LOWEST_NOTE_MIN, INSTANCE_LOWEST_NOTE_MAX },
  { "HI NOTE",  INSTANCE_HIGHEST_NOTE_MIN, INSTANCE_HIGHEST_NOTE_MAX },
  { "REFRESH", NOTE_REFRESH_MIN, NOTE_REFRESH_MAX },
  { "PB RNG",  PB_RANGE_MIN, PB_RANGE_MAX },
  { "PB STEP",  PB_STEP_MIN, PB_STEP_MAX },
  { "MW RNG",  MW_RANGE_MIN, MW_RANGE_MAX },
  { "MW ASGN",  MW_ASSIGN_MIN, MW_ASSIGN_MAX },
  { "MW MODE",  MW_MODE_MIN, MW_MODE_MAX },
  { "FC RNG",  FC_RANGE_MIN, FC_RANGE_MAX },
  { "FC ASGN",  FC_ASSIGN_MIN, FC_ASSIGN_MAX },
  { "FC MODE",  FC_MODE_MIN, FC_MODE_MAX },
  { "BC RNG",  BC_RANGE_MIN, BC_RANGE_MAX },
  { "BC ASGN",  BC_ASSIGN_MIN, BC_ASSIGN_MAX },
  { "BC MODE",  BC_MODE_MIN, BC_MODE_MAX },
  { "AT RNG",  AT_RANGE_MIN, AT_RANGE_MAX },
  { "AT ASGN",  AT_ASSIGN_MIN, AT_ASSIGN_MAX },
  { "AT MODE",  AT_MODE_MIN, AT_MODE_MAX },
  { "LO NOTE",  EP_LOWEST_NOTE_MIN, EP_LOWEST_NOTE_MAX },
  { "HI NOTE",  EP_HIGHEST_NOTE_MIN, EP_HIGHEST_NOTE_MAX },
  { "NZ TRIG",  0, 1 },
  { "VOLUME",   0, 100 },
  { "V GROUP",  0, NUM_VOICE_GROUPS - 1 },
  { "DRM VOL",  0, 100 },
  { "SAMPLE",   0, NUM_DRUMSET_CONFIG - 2 },
};

// Dexed controller fields: storage and SysEx parameter number (UI_func_dexed_controllers)
FLASHMEM static uint8_t* ni_if_dx_ptr(uint8_t f, uint8_t inst, uint8_t& sysex)
{
  dexed_t& d = configuration.dexed[inst];
  sysex = 0;
  switch (f) {
  case IF_DX_POOL:  return &d.pool;
  case IF_DX_POLY:  return &d.polyphony;
  case IF_DX_LOWN:  return &d.lowest_note;
  case IF_DX_HIGHN: return &d.highest_note;
  case IF_DX_NREF:  return &d.note_refresh;
  case IF_DX_PBR:   sysex = 65; return &d.pb_range;
  case IF_DX_PBS:   sysex = 66; return &d.pb_step;
  case IF_DX_MWR:   sysex = 70; return &d.mw_range;
  case IF_DX_MWA:   sysex = 71; return &d.mw_assign;
  case IF_DX_MWM:   return &d.mw_mode;
  case IF_DX_FCR:   sysex = 72; return &d.fc_range;
  case IF_DX_FCA:   sysex = 73; return &d.fc_assign;
  case IF_DX_FCM:   return &d.fc_mode;
  case IF_DX_BCR:   sysex = 74; return &d.bc_range;
  case IF_DX_BCA:   sysex = 75; return &d.bc_assign;
  case IF_DX_BCM:   return &d.bc_mode;
  case IF_DX_ATR:   sysex = 76; return &d.at_range;
  case IF_DX_ATA:   sysex = 77; return &d.at_assign;
  case IF_DX_ATM:   return &d.at_mode;
  }
  return NULL;
}

// the row of the MIDI CHANNELS page (= the engine row, engines.h) of a sequencer instrument, 0xFF: none
FLASHMEM static uint8_t ni_midi_row(uint8_t ins)
{
  switch (ins) {
  case USEQ_INS_DX1: case USEQ_INS_DX2: case USEQ_INS_DX3: case USEQ_INS_DX4:
    return (ins - USEQ_INS_DX1 < NUM_DEXED) ? (uint8_t)(ins - USEQ_INS_DX1) : 0xFF;
#ifdef GRANULAR
  case USEQ_INS_GRANULAR:  return 4;
#endif
  case USEQ_INS_EPIANO:    return 5;
  case USEQ_INS_TRIO:      return 6;
  case USEQ_INS_TRIO2:     return 7;
  case USEQ_INS_ANALOG:    return 8;
  case USEQ_INS_ANALOG2:   return 9;
  case USEQ_INS_MSYNTH1:   return 10;
  case USEQ_INS_MSYNTH2:   return 11;
  case USEQ_INS_BRAIDS:    return 12;
  case USEQ_INS_MSP1:      return 13;
  case USEQ_INS_MSP2:      return 14;
  case USEQ_INS_DRUM:      return 15;
  case USEQ_INS_SLICES:    return 16;
  case USEQ_INS_SYNTHDRUMS: return 17;
  }
  return 0xFF;
}

FLASHMEM static int16_t ni_if_get(const NiParam& p)
{
  if (p.a == IF_MIDICH) {
    const uint8_t ch = engine_channel(p.b);
    return ch == MIDI_CHANNEL_ABSENT ? MIDI_CHANNEL_OFF : ch;
  }
  switch (p.a) {
  case IF_EP_LOWN:   return configuration.epiano.lowest_note;
  case IF_EP_HIGHN:  return configuration.epiano.highest_note;
  case IF_MS_NZTRIG: return microsynth[p.b].trigger_noise_with_osc ? 1 : 0;
  case IF_MSP_VOL:   return msp[p.b].sound_intensity;
  case IF_DRM_VGRP:  return drum_config[p.b].voice_group;
  case IF_DRM_MVOL:  return drm_volume_getter(NULL);
#ifdef GRANULAR
  case IF_GR_SAMPLE: return granular_params.sample_note;
#endif
  }
  uint8_t sx;
  const uint8_t* v = ni_if_dx_ptr(p.a, p.b, sx);
  return v ? *v : 0;
}

// write and apply; v is already constrained to the field's range
FLASHMEM static bool ni_if_set(const NiParam& p, int16_t v)
{
  if (p.a == IF_MIDICH) {
#ifdef GRANULAR
    // granular: through its own setter (as the granular page), which has no OMNI
    if (p.b == 4) { granular_set_param_value(16, v < 1 ? 1 : v); return true; }
#endif
    if (!engine_present(p.b)) return false;      // the row: the engine's (engines.h)
    engine_set_channel(p.b, (uint8_t)v);
    return true;
  }
  switch (p.a) {
  case IF_EP_LOWN:   configuration.epiano.lowest_note = (uint8_t)v; return true;
  case IF_EP_HIGHN:  configuration.epiano.highest_note = (uint8_t)v; return true;
  case IF_MS_NZTRIG: microsynth[p.b].trigger_noise_with_osc = v != 0; return true;
  case IF_MSP_VOL:   msp[p.b].sound_intensity = (uint8_t)v; return true;
  case IF_DRM_VGRP:  drum_config[p.b].voice_group = (uint8_t)v; return true;
  case IF_DRM_MVOL:  drm_volume_setter(NULL, v); return true;
#ifdef GRANULAR
  case IF_GR_SAMPLE: granular_set_param_value(0, v); return true;
#endif
  }

  const uint8_t inst = p.b;
  uint8_t sysex;
  uint8_t* f = ni_if_dx_ptr(p.a, inst, sysex);
  if (!f) return false;
  *f = (uint8_t)v;
  dexed_t& d = configuration.dexed[inst];
  switch (p.a) {
  case IF_DX_POOL:                                    // as the voice select page
    if (!load_sd_voice(d.pool, d.bank, d.voice, inst)) load_sd_voice(d.pool, 0, 0, inst);
    reset_live_modifiers();
    ni_favc.ok = false;
    break;
  case IF_DX_POLY: MicroDexed[inst]->setMaxNotes(v); break;
  case IF_DX_NREF: MicroDexed[inst]->setNoteRefreshMode(v); break;
  case IF_DX_LOWN: case IF_DX_HIGHN: break;
  default:                                            // the controllers (dexed_controller_setter)
    MicroDexed[inst]->setPBController(d.pb_range, d.pb_step);
    MicroDexed[inst]->setMWController(d.mw_range, d.mw_assign, d.mw_mode);
    MicroDexed[inst]->setFCController(d.fc_range, d.fc_assign, d.fc_mode);
    MicroDexed[inst]->setBCController(d.bc_range, d.bc_assign, d.bc_mode);
    MicroDexed[inst]->setATController(d.at_range, d.at_assign, d.at_mode);
    MicroDexed[inst]->ControllersRefresh();
    if (sysex) send_sysex_param(d.midi_channel, sysex, *f, 2);
    break;
  }
  return true;
}

FLASHMEM static void ni_if_fmt(const NiParam& p, int16_t v, char* b)
{
  switch (p.a) {
  case IF_MIDICH:
    if (v == MIDI_CHANNEL_OMNI) strcpy(b, PSTR("OMNI"));
    else if (v >= MIDI_CHANNEL_OFF) strcpy(b, PSTR("OFF"));
    else sprintf(b, PSTR("%d"), v);
    return;
  case IF_DX_POOL: sprintf(b, PSTR("%02d"), v); return;
  case IF_DX_LOWN: case IF_DX_HIGHN: case IF_EP_LOWN: case IF_EP_HIGHN: {
    char n[6];
    getNoteName(n, (uint8_t)v);
    strlcpy(b, n, 8);
    return;
  }
  case IF_DX_NREF: strcpy(b, v ? PSTR("RETRIG") : PSTR("NORMAL")); return;
  case IF_MS_NZTRIG: strcpy(b, v ? PSTR("ON") : PSTR("OFF")); return;
  case IF_DRM_VGRP: if (v) sprintf(b, PSTR("G%d"), v); else strcpy(b, PSTR("SHARED")); return;
  case IF_GR_SAMPLE:
    strlcpy(b, drum_config[v].name, 8);
    if (!b[0]) sprintf(b, PSTR("SMP %d"), v);
    return;
  case IF_DX_MWA: case IF_DX_FCA: case IF_DX_BCA: case IF_DX_ATA:   // bits: pitch, amp, EG bias
    if (!v) { strcpy(b, PSTR("NONE")); return; }
    b[0] = 0;
    if (v & 1) strcat(b, PSTR("P"));
    if (v & 2) strcat(b, b[0] ? PSTR("+A") : PSTR("A"));
    if (v & 4) strcat(b, b[0] ? PSTR("+E") : PSTR("E"));
    return;
  case IF_DX_MWM: case IF_DX_FCM: case IF_DX_BCM: case IF_DX_ATM: {
    static const char n[3][7] PROGMEM = { "LINEAR", "REV", "DIRECT" };
    strcpy(b, n[v <= 2 ? v : 0]);
    return;
  }
  }
  sprintf(b, PSTR("%d"), v);
}

// sequencer track fields
enum : uint8_t {
  TF_DEVICE = 0, TF_CHANNEL, TF_TRANSP, TF_VELO, TF_SWING, TF_QUANT, TF_HARM, TF_CHORDV,
  TF_MUTE, TF_SOLO, TF_LIVELEN, TF_ARP, TF_RATE, TF_OCT, TF_OCTSH, TF_GATE, TF_STEPS,
  TF_MAXN, TF_EUCL, TF_EUOFF, TF_REPEAT, TF_ASWING, TF_LATCH, TF_FREE, TF_FADE, TF_ARPVEL,
  TF_COUNT
};

struct NiTrkField {
  char label[9];
  int16_t lo, hi;
};

static const NiTrkField NI_TF[TF_COUNT] PROGMEM = {
  { "DEVICE",   0, USEQ_DEV_CV },
  { "MIDI CH",  1, 16 },
  { "TRANSP",   -48, 48 },
  { "VELOCITY", 0, 127 },
  { "SWING",    -50, 50 },
  { "REC QUAN", 0, USEQ_Q_4 },
  { "HARMONIZ", 0, USEQ_HARM_COUNT - 1 },
  { "CHORD VC", 0, 8 },
  { "MUTE",     0, 1 },
  { "SOLO",     0, 1 },
  { "LOOP LEN", 1, USEQ_MAX_STEPS },
  { "ARP",      0, USEQ_ARP_COUNT },        // 0 = off, else mode + 1
  { "RATE",     0, 7 },
  { "RANGE",    1, 4 },
  { "OCT SHFT", -2, 2 },
  { "GATE",     5, 200 },
  { "STEPS",    0, 64 },
  { "MAX NOTE", 0, 64 },
  { "EUCLID",   0, 16 },
  { "ROTATE",   0, 15 },
  { "REPEAT",   0, 8 },
  { "ARP SWNG", 0, 50 },
  { "LATCH",    0, 1 },
  { "FREERUN",  0, 1 },
  { "FADE OUT", 0, 1 },
  { "ARP VEL",  0, 127 },
};

// ARP RATE in musical order (as the sequencer's TRACK page)
static const uint8_t NI_RATE[8] PROGMEM = { USEQ_Q_128, USEQ_Q_64, USEQ_Q_32, USEQ_Q_16T, USEQ_Q_16, USEQ_Q_8T, USEQ_Q_8, USEQ_Q_4 };

FLASHMEM static int16_t ni_tf_get(uint8_t t, uint8_t f)
{
  const UseqTrack& k = ni_trk(t);
  switch (f) {
  case TF_DEVICE:  return k.device;
  case TF_CHANNEL: return k.channel;
  case TF_TRANSP:  return k.transpose;
  case TF_VELO:    return k.velocity;
  case TF_SWING:   return k.swing;
  case TF_QUANT:   return k.quantize;
  case TF_HARM:    return k.harmonize;
  case TF_CHORDV:  return k.chordVoices;
  case TF_MUTE:    return (k.flags & USEQ_TRK_MUTE) ? 1 : 0;
  case TF_SOLO:    return (k.flags & USEQ_TRK_SOLO) ? 1 : 0;
  case TF_LIVELEN: return k.livePattern != USEQ_NONE ? useqStore.header(k.livePattern).length : useqStore.song().liveDefaultLen;
  case TF_ARP:     return k.arp.enabled ? k.arp.mode + 1 : 0;
  case TF_RATE:
    for (uint8_t i = 0; i < 8; i++) if (NI_RATE[i] == k.arp.rate) return i;
    return 4;
  case TF_OCT:     return k.arp.octaves;
  case TF_OCTSH:   return k.arp.octShift;
  case TF_GATE:    return k.arp.gate;
  case TF_STEPS:   return k.arp.steps;
  case TF_MAXN:    return k.arp.maxNotes;
  case TF_EUCL:    return k.arp.euclid;
  case TF_EUOFF:   return k.arp.euclidOffs;
  case TF_REPEAT:  return k.arp.noteRepeat;
  case TF_ASWING:  return k.arp.swing;
  case TF_LATCH:   return k.arp.latch;
  case TF_FREE:    return k.arp.freerun;
  case TF_FADE:    return k.arp.fade;
  case TF_ARPVEL:  return k.arp.velocity;
  }
  return 0;
}

FLASHMEM static void ni_tf_set(uint8_t t, uint8_t f, int16_t v)
{
  UseqTrack& k = ni_trk(t);
  v = constrain(v, (int16_t)NI_TF[f].lo, (int16_t)NI_TF[f].hi);
  switch (f) {
  case TF_DEVICE:  useq_input_all_off(); k.device = (uint8_t)v; break;
  case TF_CHANNEL: useq_input_all_off(); k.channel = (uint8_t)v; break;
  case TF_TRANSP:  k.transpose = (int8_t)v; break;
  case TF_VELO:    k.velocity = (uint8_t)v; break;
  case TF_SWING:   k.swing = (int8_t)v; break;
  case TF_QUANT:   k.quantize = (uint8_t)v; break;
  case TF_HARM:    k.harmonize = (uint8_t)v; break;
  case TF_CHORDV:  k.chordVoices = (uint8_t)v; break;
  case TF_MUTE:    useqEngine.requestMute(t, v != 0, USEQ_MUTE_NOW); return;
  case TF_SOLO:    if (v) k.flags |= USEQ_TRK_SOLO; else k.flags &= (uint8_t)~USEQ_TRK_SOLO; break;
  case TF_LIVELEN: {
    const uint8_t p = useqStore.liveEnsurePattern(t);
    if (p != USEQ_NONE) useqStore.setLength(p, (uint8_t)v);
    useqStore.song().liveDefaultLen = (uint8_t)v;
    break;
  }
  case TF_ARP:
    if (v == 0) k.arp.enabled = 0;
    else { k.arp.enabled = 1; k.arp.mode = (uint8_t)(v - 1); }
    break;
  case TF_RATE:    k.arp.rate = NI_RATE[v]; break;
  case TF_OCT:     k.arp.octaves = (uint8_t)v; break;
  case TF_OCTSH:   k.arp.octShift = (int8_t)v; break;
  case TF_GATE:    k.arp.gate = (uint8_t)v; break;
  case TF_STEPS:   k.arp.steps = (uint8_t)v; break;
  case TF_MAXN:    k.arp.maxNotes = (uint8_t)v; break;
  case TF_EUCL:    k.arp.euclid = (uint8_t)v; break;
  case TF_EUOFF:   k.arp.euclidOffs = (uint8_t)v; break;
  case TF_REPEAT:  k.arp.noteRepeat = (uint8_t)v; break;
  case TF_ASWING:  k.arp.swing = (int8_t)v; break;
  case TF_LATCH:   k.arp.latch = (uint8_t)v; break;
  case TF_FREE:    k.arp.freerun = (uint8_t)v; break;
  case TF_FADE:    k.arp.fade = (uint8_t)v; break;
  case TF_ARPVEL:  k.arp.velocity = (uint8_t)v; break;
  }
  useqEngine.refreshTrack(t);
}

FLASHMEM static void ni_tf_fmt(uint8_t f, int16_t v, char* b)
{
  switch (f) {
  case TF_DEVICE: {
    static const char n[5][6] PROGMEM = { "INT", "USB H", "DIN", "USB D", "CV" };
    strcpy(b, n[v <= USEQ_DEV_CV ? v : 0]);
    return;
  }
  case TF_TRANSP: case TF_SWING: case TF_OCTSH: sprintf(b, PSTR("%+d"), v); return;
  case TF_VELO: case TF_ARPVEL: if (v) sprintf(b, PSTR("%d"), v); else strcpy(b, PSTR("NOTE")); return;
  case TF_QUANT: strcpy(b, useq_quantize_name((uint8_t)v)); return;
  case TF_HARM: {
    static const char n[USEQ_HARM_COUNT][6] PROGMEM = { "OFF", "TRANS", "MELOD", "BASS", "ROOT" };
    strcpy(b, n[v < USEQ_HARM_COUNT ? v : 0]);
    return;
  }
  case TF_CHORDV: if (v) sprintf(b, PSTR("%d"), v); else strcpy(b, PSTR("AS ENT")); return;
  case TF_MUTE: case TF_SOLO: case TF_LATCH: case TF_FREE: case TF_FADE: strcpy(b, v ? PSTR("ON") : PSTR("OFF")); return;
  case TF_LIVELEN: sprintf(b, PSTR("%d ST"), v); return;
  case TF_ARP: if (v) strlcpy(b, useq_arp_mode_name((uint8_t)(v - 1)), 7); else strcpy(b, PSTR("OFF")); return;
  case TF_RATE: strcpy(b, useq_quantize_name(NI_RATE[v & 7])); return;
  case TF_OCT: sprintf(b, PSTR("%d OCT"), v); return;
  case TF_GATE: case TF_ASWING: sprintf(b, PSTR("%d %%"), v); return;
  case TF_STEPS: case TF_MAXN: if (v) sprintf(b, PSTR("%d"), v); else strcpy(b, PSTR("ALL")); return;
  case TF_EUCL: if (v) sprintf(b, PSTR("%d/16"), v); else strcpy(b, PSTR("OFF")); return;
  }
  sprintf(b, PSTR("%d"), v);
}

FLASHMEM static bool ni_tf_visible(uint8_t t, uint8_t f)
{
  const UseqTrack& k = ni_trk(t);
  const bool midi = k.device != USEQ_DEV_INTERNAL && k.device != USEQ_DEV_CV;
  const bool melodic = !ni_trk_kit(t);
  const bool arp = melodic && k.arp.enabled;
  switch (f) {
  case TF_CHANNEL: return midi;
  case TF_LIVELEN: return k.mode == USEQ_TRACK_LIVE;
  case TF_HARM: case TF_CHORDV: case TF_ARP: case TF_ARPVEL: return melodic;
  case TF_RATE: case TF_OCT: case TF_OCTSH: case TF_GATE: case TF_STEPS: case TF_MAXN:
  case TF_EUCL: case TF_EUOFF: case TF_REPEAT: case TF_ASWING: case TF_LATCH: case TF_FREE: case TF_FADE:
    return arp;
  }
  return true;
}

// SCC instrument (and instance) of a sequencer instrument code
FLASHMEM static bool ni_scc_inst(uint8_t ins, uint8_t& inst, uint8_t& sub)
{
  sub = 0;
  switch (ins) {
  case USEQ_INS_DX1: case USEQ_INS_DX2: case USEQ_INS_DX3: case USEQ_INS_DX4:
    sub = ins - USEQ_INS_DX1;
    if (sub >= NUM_DEXED) return false;
    inst = SCC_I_DEXED; return true;
  case USEQ_INS_EPIANO:  inst = SCC_I_EPIANO; return true;
  case USEQ_INS_MSYNTH1: inst = SCC_I_MSYNTH; return true;
  case USEQ_INS_MSYNTH2: inst = SCC_I_MSYNTH; sub = 1; return true;
  case USEQ_INS_BRAIDS:  inst = SCC_I_BRAIDS; return true;
#ifdef GRANULAR
  case USEQ_INS_GRANULAR: inst = SCC_I_GRANULAR; return true;
#endif
  case USEQ_INS_TRIO:    inst = SCC_I_TRIO; return true;
  case USEQ_INS_TRIO2:   inst = SCC_I_TRIO; sub = 1; return true;
  case USEQ_INS_ANALOG:  inst = SCC_I_ANALOG; return true;
  case USEQ_INS_ANALOG2: inst = SCC_I_ANALOG; sub = 1; return true;
  case USEQ_INS_DRUM:    inst = SCC_I_DRUMS; sub = ni_drum_sub; return true;
  case USEQ_INS_SYNTHDRUMS: inst = SCC_I_SDRUMS; sub = ni_sdrum_sub; return true;
  }
  return false;
}

// parameters of the MIDI mapping table that the new interface does not show:
// Dexed has no lowpass filter in the audio path (CUTOFF / RESONANCE)
static const uint8_t NI_HIDDEN_IDS[] PROGMEM = { 94, 95 };

// an SDRUM knob the key's model does not use, or a hidden parameter
FLASHMEM static bool ni_scc_unused(uint8_t i, uint8_t sub)
{
  const scc_param_t& p = SCC_PARAMS[i];
  for (uint8_t k = 0; k < sizeof(NI_HIDDEN_IDS); k++)
    if (p.id == NI_HIDDEN_IDS[k]) return true;
  if (p.vt != SCC_VT_SDKNOB) return false;
  const uint8_t model = synth_drums().model(sub);
  return p.arg >= AudioSynthDrums::knobCount(model) || AudioSynthDrums::sampleKnob(model) == (int8_t)p.arg;
}

// A Synth Drums knob shown as a list or a toggle, a signed number, semitones or a percentage (see
// AudioSynthDrums::knobKind): the kind (KK_BAR for any other parameter), and the key's model and the knob.
// A list or toggle is edited as its choice 0..steps-1 and stored as the engine reads it; MIDI CC (scc_set) writes raw.
FLASHMEM static AudioSynthDrums::KnobKind ni_sd_kind(const NiParam& p, uint8_t& model, uint8_t& knob)
{
  model = knob = 0;
  if (p.kind != NP_SCC || SCC_PARAMS[p.a].vt != SCC_VT_SDKNOB) return AudioSynthDrums::KK_BAR;
  model = synth_drums().model(p.b);
  knob = SCC_PARAMS[p.a].arg;
  return AudioSynthDrums::knobKind(model, knob);
}

FLASHMEM static int16_t np_lo(const NiParam& p)
{
  switch (p.kind) {
  case NP_SCC: return scc_lo(p.a);
  case NP_TRK: return NI_TF[p.a].lo;
  case NP_INS: return NI_IF[p.a].lo;
  case NP_PRESET: return (p.a == PR_DX_VOICE || p.a == PR_DX_BANK) ? -1 : 0;   // one step beyond: the direction always counts
  default:     return 0;
  }
}

FLASHMEM static int16_t np_hi(const NiParam& p)
{
  switch (p.kind) {
  case NP_SCC: {
    uint8_t m, k;
    const AudioSynthDrums::KnobKind kk = ni_sd_kind(p, m, k);
    if (kk == AudioSynthDrums::KK_LIST || kk == AudioSynthDrums::KK_TOGGLE) return AudioSynthDrums::knobSteps(m, k) - 1;
    return scc_hi(p.a);
  }
  case NP_TRK: return NI_TF[p.a].hi;
  case NP_INS: return NI_IF[p.a].hi;
  case NP_PRESET:
    switch (p.a) {
    case PR_DX_BANK:   return MAX_BANKS;           // clamped to MAX_BANKS - 1 without a favourites filter
    case PR_DX_VOICE:  return MAX_VOICES;
    case PR_DX_FAV:    return 1;
    case PR_DX_BROWSE: return 3;
    default:           return 99;
    }
  default:     return p.a == SCC_I_DRUMS ? NUM_DRUMSET_CONFIG - 2 : AudioSynthDrums::kKeys - 1;
  }
}

FLASHMEM static int16_t np_get(const NiParam& p, uint8_t t)
{
  switch (p.kind) {
  case NP_SCC: {
    uint8_t m, k;
    const AudioSynthDrums::KnobKind kk = ni_sd_kind(p, m, k);
    if (kk == AudioSynthDrums::KK_LIST || kk == AudioSynthDrums::KK_TOGGLE)
      return AudioSynthDrums::knobIndex(m, k, (uint8_t)scc_get(p.a, p.b));
    return scc_get(p.a, p.b);
  }
  case NP_TRK: return ni_tf_get(t, p.a);
  case NP_PRESET: return ni_pr_get(p);
  case NP_INS: return ni_if_get(p);
  default:     return p.a == SCC_I_DRUMS ? ni_drum_sub : ni_sdrum_sub;
  }
}

// true if the value changed
FLASHMEM static bool np_set(const NiParam& p, uint8_t t, int16_t v)
{
  v = constrain(v, np_lo(p), np_hi(p));
  if (np_get(p, t) == v) return false;
  switch (p.kind) {
  case NP_SCC: {
    uint8_t m, k;
    const AudioSynthDrums::KnobKind kk = ni_sd_kind(p, m, k);
    if (kk == AudioSynthDrums::KK_LIST || kk == AudioSynthDrums::KK_TOGGLE)
      return scc_set(p.a, p.b, AudioSynthDrums::knobValue(m, k, (uint8_t)v));
    return scc_set(p.a, p.b, v);
  }
  case NP_TRK: ni_tf_set(t, p.a, v); return true;
  case NP_PRESET: return ni_pr_set(p, v);
  case NP_INS: return ni_if_set(p, v);
  default:
    if (p.a == SCC_I_DRUMS) ni_drum_sub = (uint8_t)v; else ni_sdrum_sub = (uint8_t)v;
    return true;
  }
}

FLASHMEM static void np_label(const NiParam& p, char* b)
{
  switch (p.kind) {
  case NP_TRK: strcpy(b, NI_TF[p.a].label); break;
  case NP_INS: strcpy(b, NI_IF[p.a].label); break;
  case NP_SUB: strcpy(b, p.a == SCC_I_DRUMS ? PSTR("SAMPLE") : PSTR("KEY")); break;
  case NP_PRESET: {
    static const char n[5][9] PROGMEM = { "BANK", "VOICE", "PRESET", "FAVORITE", "BROWSE" };
    strcpy(b, n[p.a < 5 ? p.a : 0]);
    break;
  }
  default: {
    const scc_param_t& s = SCC_PARAMS[p.a];
    const char* n = s.name;
    if (s.vt == SCC_VT_SDKNOB) {
      const char* kn = AudioSynthDrums::knobName(synth_drums().model(p.b), s.arg);
      if (kn && kn[0]) n = kn;
    }
    uint8_t i = 0;
    for (; n[i] && i < 8; i++) b[i] = (n[i] >= 'a' && n[i] <= 'z') ? (char)(n[i] - 32) : n[i];
    b[i] = 0;
  }
  }
}

/* Centred parameters. Some are stored unsigned with a centre value (the
 * classic pages print them with the centre subtracted), others are signed.
 * Returns how to show the value; c = the centre value.                   */
enum : uint8_t { NI_CM_NONE = 0, NI_CM_OFFSET, NI_CM_PAN, NI_CM_SEMI48 };

struct NiCenter { uint8_t id; uint8_t center; uint8_t mode; };
static const NiCenter NI_CENTERS[] PROGMEM = {
  {  87,  24, NI_CM_OFFSET },   // DEXED TRANSPOSE   0..48,  24 = 0
  {  88, 100, NI_CM_OFFSET },   // DEXED FINE TUNE   1..199, 100 = 0
  { 118,  24, NI_CM_OFFSET },   // EPIANO TRANSPOSE  0..48,  24 = 0
  { 124, 100, NI_CM_OFFSET },   // EPIANO TUNE       1..199, 100 = 0
  {  74,  50, NI_CM_SEMI48 },   // GRANULAR PITCH    0..100, 50 = 0
};

FLASHMEM static uint8_t np_center(const NiParam& p, int16_t& c)
{
  c = 0;
  if (p.kind == NP_TRK) return NI_TF[p.a].lo < 0 ? NI_CM_OFFSET : NI_CM_NONE;
  if (p.kind != NP_SCC) return NI_CM_NONE;
  {
    uint8_t m, k;
    const AudioSynthDrums::KnobKind kk = ni_sd_kind(p, m, k);
    if (kk == AudioSynthDrums::KK_SIGNED || kk == AudioSynthDrums::KK_SEMI) { c = 64; return NI_CM_OFFSET; }   // 64 = none
  }
  const scc_param_t& s = SCC_PARAMS[p.a];
  for (uint8_t i = 0; i < sizeof(NI_CENTERS) / sizeof(NI_CENTERS[0]); i++)
    if (NI_CENTERS[i].id == s.id) { c = NI_CENTERS[i].center; return NI_CENTERS[i].mode; }
  const int16_t lo = scc_lo(p.a), hi = scc_hi(p.a);
  if (strcmp(s.name, PSTR("PAN")) == 0 && lo < hi) {   // 0..40 -> 20, 0..127 -> 64, -99..99 -> 0
    c = (int16_t)((lo + hi + 1) >> 1);
    return NI_CM_PAN;
  }
  if (lo < 0 && hi > 0) return NI_CM_OFFSET;      // signed (TRANSP, COARSE, DETUNE ...)
  return NI_CM_NONE;
}

FLASHMEM static void np_fmt(const NiParam& p, int16_t v, char* b)
{
  if (p.kind == NP_TRK) { ni_tf_fmt(p.a, v, b); return; }
  if (p.kind == NP_INS) { ni_if_fmt(p, v, b); return; }
  if (p.kind == NP_PRESET) {
    if (p.a == PR_DX_BANK) sprintf(b, PSTR("%02d"), v);
    else if (p.a == PR_DX_VOICE) sprintf(b, ni_is_fav(p.b) ? PSTR("%02d *") : PSTR("%02d"), v + 1);
    else if (p.a == PR_DX_FAV) strcpy(b, v ? PSTR("YES") : PSTR("NO"));
    else if (p.a == PR_DX_BROWSE) {
      static const char n[4][7] PROGMEM = { "ALL", "FAVS", "NO FAV", "RANDOM" };
      strcpy(b, n[v & 3]);
    }
    else sprintf(b, ni_braids_exists((uint8_t)v) ? PSTR("P%02d") : PSTR("P%02d -"), v);
    return;
  }
  if (p.kind == NP_SUB) {
    if (p.a == SCC_I_DRUMS) {
      strlcpy(b, drum_config[v].name, 9);
      if (!b[0]) sprintf(b, PSTR("SMP %d"), v);
    }
    else {
      const char* m = AudioSynthDrums::modelName(synth_drums().model((uint8_t)v));
      char tmp[12];
      strlcpy(tmp, m ? m : "", sizeof tmp);
      for (char* c = tmp; *c; c++) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 32);
      tmp[6] = 0;
      snprintf(b, 10, PSTR("%u "), (unsigned)((v + 1) % 100));   // key 1..11, then the model
      strlcat(b, tmp, 10);
    }
    return;
  }
  const scc_param_t& s = SCC_PARAMS[p.a];
  if (s.vt == SCC_VT_PRESET_AN || s.vt == SCC_VT_PRESET_TRIO) { sprintf(b, PSTR("%d"), v + 1); return; }
  {
    uint8_t m, k;
    const AudioSynthDrums::KnobKind kk = ni_sd_kind(p, m, k);
    if (kk == AudioSynthDrums::KK_LIST || kk == AudioSynthDrums::KK_TOGGLE) {   // v is the choice
      strlcpy(b, AudioSynthDrums::knobChoice(m, k, (uint8_t)v), 10);
      for (char* ch = b; *ch; ch++) if (*ch >= 'a' && *ch <= 'z') *ch = (char)(*ch - 32);
      return;
    }
    if (kk == AudioSynthDrums::KK_SEMI) { sprintf(b, PSTR("%+d ST"), (int)AudioSynthDrums::knobShown(m, k, (uint8_t)v)); return; }
    if (kk == AudioSynthDrums::KK_PERCENT) { sprintf(b, PSTR("%d%%"), (int)AudioSynthDrums::knobShown(m, k, (uint8_t)v)); return; }
  }
  int16_t c;
  switch (np_center(p, c)) {
  case NI_CM_PAN:
    if (v == c) strcpy(b, PSTR("C"));
    else sprintf(b, v < c ? PSTR("L%d") : PSTR("R%d"), v < c ? c - v : v - c);
    return;
  case NI_CM_SEMI48:     // granular PITCH: 0..100 = -24..+24 semitones (granular.cpp)
    sprintf(b, PSTR("%+d ST"), (int)lroundf(v * 48.0f / 100.0f - 24.0f));
    return;
  case NI_CM_OFFSET:
    sprintf(b, PSTR("%+d"), v - c);
    return;
  default:
    sprintf(b, PSTR("%d"), v);
  }
}

// 0..1000 for the knob
FLASHMEM static int16_t np_pm(const NiParam& p, int16_t v);

// the knob of a centred parameter fills from its centre: per mille, -1 = from the start
FLASHMEM static int16_t np_cpm(const NiParam& p)
{
  int16_t c;
  if (np_center(p, c) == NI_CM_NONE) return -1;
  return np_pm(p, c);
}

FLASHMEM static int16_t np_pm(const NiParam& p, int16_t v)
{
  const int16_t lo = np_lo(p), hi = np_hi(p);
  if (hi <= lo) return 0;
  return (int16_t)(((int32_t)(v - lo) * 1000) / (hi - lo));
}


// one step for a value change, scaled for big ranges and fast turns
FLASHMEM static int16_t np_step(const NiParam& p, uint16_t speed)
{
  const int16_t range = np_hi(p) - np_lo(p);
  int16_t s = range >= 1000 ? range / 200 : (range >= 300 ? range / 100 : 1);
  if (s < 1) s = 1;
  if (speed > 1) s *= (int16_t)(speed > 6 ? 6 : speed);
  return s;
}

/* --- the knob lists of the track page ------------------------------- */
#define NI_MAXP 64
static NiParam ni_p[NI_MAXP];
static uint8_t ni_np = 0;

FLASHMEM static void ni_build_sound(uint8_t t)
{
  ni_np = 0;
  const uint8_t ins = ni_trk_ins(t);
  const uint8_t mrow = ni_midi_row(ins);
  const bool midi = mrow != 0xFF && engine_channel(mrow) != MIDI_CHANNEL_ABSENT;
  uint8_t inst, sub;
  if (!ni_scc_inst(ins, inst, sub)) {               // MSP, SLICES: volume and MIDI channel
    if (ins == USEQ_INS_MSP1 || ins == USEQ_INS_MSP2)
      ni_p[ni_np++] = { NP_INS, IF_MSP_VOL, (uint8_t)(ins - USEQ_INS_MSP1) };
    if (midi) ni_p[ni_np++] = { NP_INS, IF_MIDICH, mrow };
    return;
  }
#ifdef GRANULAR
  if (inst == SCC_I_GRANULAR) ni_p[ni_np++] = { NP_INS, IF_GR_SAMPLE, 0 };
#endif
  if (inst == SCC_I_DRUMS || inst == SCC_I_SDRUMS) ni_p[ni_np++] = { NP_SUB, inst, 0 };
  if (inst == SCC_I_DEXED) {                       // voice: pool, bank and voice
    ni_p[ni_np++] = { NP_INS, IF_DX_POOL, sub };
    ni_p[ni_np++] = { NP_PRESET, PR_DX_BANK, sub };
    ni_p[ni_np++] = { NP_PRESET, PR_DX_VOICE, sub };
    ni_p[ni_np++] = { NP_PRESET, PR_DX_BROWSE, sub };
  }
  if (inst == SCC_I_BRAIDS) ni_p[ni_np++] = { NP_PRESET, PR_BRAIDS, 0 };
  for (uint8_t i = 0; i < SCC_NUM && ni_np < NI_MAXP; i++) {
    if (SCC_PARAMS[i].inst != inst) continue;
    if (ni_scc_unused(i, sub)) continue;
    ni_p[ni_np++] = { NP_SCC, i, sub };
  }
  // the settings of the classic setup / controller pages, after the sound
  if (inst == SCC_I_DEXED)
    for (uint8_t f = IF_DX_POLY; f <= IF_DX_ATM && ni_np < NI_MAXP; f++) ni_p[ni_np++] = { NP_INS, f, sub };
  if (inst == SCC_I_MSYNTH && ni_np < NI_MAXP) ni_p[ni_np++] = { NP_INS, IF_MS_NZTRIG, sub };
  if (inst == SCC_I_DRUMS && ni_np + 2 <= NI_MAXP) {
    ni_p[ni_np++] = { NP_INS, IF_DRM_VGRP, sub };     // the selected sample
    ni_p[ni_np++] = { NP_INS, IF_DRM_MVOL, 0 };
  }
  if (inst == SCC_I_EPIANO && ni_np + 2 <= NI_MAXP) {
    ni_p[ni_np++] = { NP_INS, IF_EP_LOWN, 0 };
    ni_p[ni_np++] = { NP_INS, IF_EP_HIGHN, 0 };
  }
  if (midi && ni_np < NI_MAXP) ni_p[ni_np++] = { NP_INS, IF_MIDICH, mrow };   // always the last one
}

static const uint8_t NI_SEQ_FIELDS[] PROGMEM = {
  TF_ARP, TF_RATE, TF_OCT, TF_GATE, TF_EUCL, TF_EUOFF,
  TF_STEPS, TF_MAXN, TF_REPEAT, TF_ASWING, TF_LATCH, TF_FREE,
  TF_TRANSP, TF_VELO, TF_SWING, TF_QUANT, TF_HARM, TF_CHORDV,
  TF_ARPVEL, TF_OCTSH, TF_FADE, TF_LIVELEN, TF_MUTE, TF_SOLO,
  TF_DEVICE, TF_CHANNEL
};

FLASHMEM static void ni_build_seq(uint8_t t)
{
  ni_np = 0;
  for (uint8_t i = 0; i < sizeof(NI_SEQ_FIELDS); i++) {
    const uint8_t f = NI_SEQ_FIELDS[i];
    if (ni_tf_visible(t, f)) ni_p[ni_np++] = { NP_TRK, f, 0 };
  }
}

FLASHMEM static void ni_build(uint8_t t)
{
  if (ni_tsub == 0) ni_build_sound(t); else ni_build_seq(t);
  if (ni_np == 0) ni_tcur = 0;
  else if (ni_tcur >= ni_np) ni_tcur = ni_np - 1;
}

/* --- the four values of a track row on the home page --------------- */
static const uint8_t NI_HEAD_IDS[][4] PROGMEM = {
  {  9,  10,  11,  17 },   // SCC_I_ANALOG: CUT RES DRV LEVEL
  { 33,  34,  37,  41 },   // SCC_I_TRIO:   CUT RES DEC LEVEL
  { 49,  50,  53,  47 },   // SCC_I_BRAIDS: COLOR TIMBRE DECAY LEVEL
  { 69,  70,  72,  73 },   // SCC_I_GRANULAR
  { 85, 100, 101,  99 },   // SCC_I_DEXED:  VOLUME REVERB DELAY1 CHORUS LVL
  {119, 121, 122, 116 },   // SCC_I_EPIANO
  {147, 149, 143, 138 },   // SCC_I_MSYNTH
  {177, 181, 174, 172 },   // SCC_I_DRUMS
  {187, 188, 189, 190 },   // SCC_I_SDRUMS
};
static uint8_t ni_head_idx[SCC_I_SDRUMS + 1][4];
static bool    ni_head_ok = false;

FLASHMEM static void ni_head_init()
{
  if (ni_head_ok) return;
  for (uint8_t i = 0; i <= SCC_I_SDRUMS; i++)
    for (uint8_t k = 0; k < 4; k++) ni_head_idx[i][k] = scc_index_of_id(NI_HEAD_IDS[i][k]);
  ni_head_ok = true;
}

// the k-th headline parameter of a track, false if none
FLASHMEM static bool ni_head_param(uint8_t t, uint8_t k, NiParam& p)
{
  uint8_t inst, sub;
  if (!ni_scc_inst(ni_trk_ins(t), inst, sub) || inst > SCC_I_SDRUMS) return false;
  ni_head_init();
  const uint8_t i = ni_head_idx[inst][k];
  if (i == MM_NONE) return false;
  p = { NP_SCC, i, sub };
  return true;
}

/* =====================================================================
 *  HEADER AND HINT LINE
 * ===================================================================== */
static const char NI_TABN[NT_COUNT][7] PROGMEM = { "TRACKS", "SEQ", "MIXER", "MASTER", "SONG", "MENU" };

FLASHMEM static int16_t ni_tab_x(uint8_t i)
{
  int16_t x = 22;
  for (uint8_t k = 0; k < i; k++) x += (int16_t)strlen(NI_TABN[k]) * 6 + 10;
  return x;
}

FLASHMEM static uint8_t ni_view_tab()
{
  switch (ni_view) {
  case NV_SEQ:  return NT_SEQ;
  case NV_MENU: return NT_MENU;
  default:      return NT_TRACKS;
  }
}

static uint8_t ni_tabst[NT_COUNT];       // drawn state: bit 0 active, bit 1 focus; 0xFF unknown

FLASHMEM static void ni_draw_tabs()
{
  const uint8_t act = ni_view_tab();
  for (uint8_t i = 0; i < NT_COUNT; i++) {
    const bool a = (i == act);
    const bool f = ni_tabs && i == ni_tabcur;
    const uint8_t st = (a ? 1 : 0) | (f ? 2 : 0);
    if (ni_tabst[i] == st) continue;
    ni_tabst[i] = st;
    const int16_t x = ni_tab_x(i), w = (int16_t)strlen(NI_TABN[i]) * 6 + 8;
    const uint16_t bg = a ? NI_CARD_HI : NI_BG;
    ug_fill(x, 2, w, 14, bg);
    ug_text(x + 4, 5, NI_TABN[i], a ? NI_WHITE : NI_DIM, bg);
    if (f) ni_frame(x, 2, w, 14, ni_accent(ni_track));
  }
}

static struct {
  int8_t run;
  int16_t bpm;
  NiBar pl, pr;
  uint8_t div;
} ni_hc;

FLASHMEM static void ni_draw_status()
{
  const bool run = useq_running();
  const int16_t bpm = (int16_t)(useq_get_bpm() + 0.5f);
  if (ni_hc.run != (int8_t)run) {
    ni_hc.run = run;
    ug_fill(252, 4, 9, 10, NI_BG);
    if (run) {
      for (int16_t i = 0; i < 5; i++) ug_fill(253 + i, 4 + i, 1, 10 - 2 * i, 0x7ED1);   // filled (no 1 px lines on the host canvas)
    }
    else ug_fill(253, 5, 8, 8, NI_DIM);
  }
  if (ni_hc.bpm != bpm) {
    ni_hc.bpm = bpm;
    char b[8];
    sprintf(b, PSTR("%3d"), bpm);
    ug_text(264, 5, b, NI_WHITE, NI_BG);
  }
  // master output level (the existing master peak analyzers): ~11 updates per second
  if (++ni_hc.div < 3) return;
  ni_hc.div = 0;
  int16_t l = ni_hc.pl.ok ? ni_hc.pl.v : 0, r = ni_hc.pr.ok ? ni_hc.pr.v : 0;
  if (master_peak_l.available()) l = (int16_t)(master_peak_l.read() * 12.0f);
  if (master_peak_r.available()) r = (int16_t)(master_peak_r.read() * 12.0f);
  ni_vbar_c(ni_hc.pl, 306, 3, 4, 12, l, l > 10 ? NI_RED : 0x7ED1, NI_LINE);
  ni_vbar_c(ni_hc.pr, 312, 3, 4, 12, r, r > 10 ? NI_RED : 0x7ED1, NI_LINE);
}

FLASHMEM static void ni_draw_header()
{
  ug_fill(0, 0, NI_W, NI_HDR_H, NI_BG);
  for (uint8_t i = 0; i < 4; i++) ug_fill(4 + i * 4, 4, 3, 10, ni_accent(i));
  ug_text(284, 5, PSTR("BPM"), NI_DIM, NI_BG);
  memset(ni_tabst, 0xFF, sizeof(ni_tabst));
  memset(&ni_hc, 0, sizeof(ni_hc));
  ni_hc.run = -1;
  ni_hc.bpm = -1;
  ni_hc.div = 2;                                    // the meters at once
  ni_draw_tabs();
  ni_draw_status();
}

// "KEY:Label|KEY:Label|..."
FLASHMEM static void ni_draw_hint_spec(const char* spec)
{
  ug_fill(0, NI_HINT_Y - 1, NI_W, 1, NI_LINE);
  ug_fill(0, NI_HINT_Y, NI_W, NI_H - NI_HINT_Y, NI_BG);
  int16_t x = 2;
  char key[12], lab[16];
  const char* s = spec;
  while (*s && x < NI_W - 12) {
    uint8_t n = 0;
    while (*s && *s != ':' && n < sizeof(key) - 1) key[n++] = *s++;
    key[n] = 0;
    if (*s == ':') s++;
    n = 0;
    while (*s && *s != '|' && n < sizeof(lab) - 1) lab[n++] = *s++;
    lab[n] = 0;
    if (*s == '|') s++;
    const int16_t kw = (int16_t)strlen(key) * 6 + 4;
    ug_fill(x, NI_HINT_Y + 1, kw, 10, NI_CARD_HI);
    ug_text(x + 2, NI_HINT_Y + 2, key, NI_TXT, NI_CARD_HI);
    x += kw + 3;
    ug_text(x, NI_HINT_Y + 2, lab, NI_DIM, NI_BG);
    x += (int16_t)strlen(lab) * 6 + 7;
  }
}

static const char* ni_hint_last = nullptr;
static bool        ni_hint_msg = false;

FLASHMEM static const char* ni_hint_text()
{
  if (ni_pk) return PSTR("R:Select|L:Category|PUSH:Insert|BACK:Cancel");
  if (ni_tabs) return PSTR("R:Tab|PUSH:Open|BACK:Tracks|START:Play");
  if (global_edit_state) return PSTR("R/L:Value|PUSH:Done|BACK:Done");
  switch (ni_view) {
  case NV_TRACKS: return PSTR("R:Select|PUSH:Open|HOLD:Mute|L:Vol|BACK:Tabs");
  case NV_SEQ:    return PSTR("R:Select|L:Value|PUSH:Edit|HOLD:Mute|BACK:Tabs");
  case NV_TRACK:  return ni_tbar ? PSTR("R:Select|PUSH:Open|HOLD:Mute|BACK:Tracks")
                                 : PSTR("R:Knob|L:Value|PUSH:Edit|HOLD:Mute|BACK:Tracks");
  default:        return PSTR("R:Select|L:Scroll|PUSH:Open|BACK:Tabs");
  }
}

FLASHMEM static void ni_draw_hint(bool force)
{
  const bool msg = millis() < ni_msg_until;
  if (msg) {
    if (!ni_hint_msg || force || ni_msg_new) {
      ni_msg_new = false;
      ug_fill(0, NI_HINT_Y - 1, NI_W, 1, NI_LINE);
      ug_fill(0, NI_HINT_Y, NI_W, NI_H - NI_HINT_Y, NI_BG);
      ug_text(4, NI_HINT_Y + 2, ni_msgbuf, NI_YEL, NI_BG);
      ni_hint_msg = true;
      ni_hint_last = nullptr;
    }
    return;
  }
  const char* h = ni_hint_text();
  if (force || ni_hint_msg || h != ni_hint_last) {
    ni_draw_hint_spec(h);
    ni_hint_last = h;
    ni_hint_msg = false;
  }
}

/* =====================================================================
 *  TRACK ROWS (TRACKS and SEQ view)
 * ===================================================================== */
static const int8_t NI_RC[16] PROGMEM = { 0, 24, 45, 59, 64, 59, 45, 24, 0, -24, -45, -59, -64, -59, -45, -24 };
static const int8_t NI_RS[16] PROGMEM = { 64, 59, 45, 24, 0, -24, -45, -59, -64, -59, -45, -24, 0, 24, 45, 59 };

static const uint8_t NI_STRIP[6] PROGMEM = { TF_TRANSP, TF_VELO, TF_SWING, TF_ARP, TF_RATE, TF_EUCL };
enum : int16_t { NI_STRIP_X = 88, NI_STRIP_W = 37 };

// what a row slot shows on screen
struct NiRowC {
  bool ok;                          // false: blank screen under the row
  // id block
  NiCol bar; NiTxt num, mode, stat;
  uint16_t dot[16]; bool dotOk; uint32_t ringKey;
  NiCol fId, fIn, fSq;
  // the TRACKS and the SEQ view never show at the same time: they share the memory
  // (a change of view clears the screen and all caches)
  union {
    struct {
      // instrument card
      uint8_t layout;               // 1 parameter bars, 2 text
      NiTxt name, lab[4], val[4], sub1, sub2;
      NiBar hb[4];
      // sequence card
      NiTxt sq[4];
      NiBar prog;
    } tr;
    struct {                        // knob strip
      NiKnob kn[6]; NiTxt kl[6], kv[6]; NiCol fk[6];
    } st;
  } v;
  // activity meter
  NiBar meter;
};
static NiRowC  ni_rc[NI_ROWS];
static uint8_t ni_meter[USEQ_NUM_TRACKS];
static uint8_t ni_lastcnt[USEQ_NUM_TRACKS];
static int16_t ni_sb_drawn = -1;        // scroll position of the drawn scrollbar

FLASHMEM static int16_t ni_row_y(uint8_t slot) { return NI_CONT_Y + (int16_t)slot * NI_ROW_H; }

FLASHMEM static bool ni_strip_ok(uint8_t t, uint8_t f)
{
  if (f == TF_RATE || f == TF_EUCL) return !ni_trk_kit(t) && ni_trk(t).arp.enabled;
  if (f == TF_ARP) return !ni_trk_kit(t);
  return true;
}

FLASHMEM static void ni_row_idblock(uint8_t t, int16_t y, NiRowC& c)
{
  const uint16_t acc = ni_accent(t), bg = NI_CARD;
  const UseqTrack& k = ni_trk(t);
  if (!c.bar.ok || c.bar.c != acc) c.fId.ok = false;   // the bar covers the frame's left column
  ni_fill_c(c.bar, NI_ID_X, y + 2, 2, 46, acc);
  char b[4];
  ni_trk_label(t, b);
  ni_tx(c.num, NI_ID_X + 6, y + 5, b, acc, bg, 3, true);
  ni_tx(c.mode, NI_ID_X + 6, y + 24,
    k.mode == USEQ_TRACK_LIVE ? PSTR("LIVE") : (k.mode == USEQ_TRACK_TAPE ? PSTR("TAPE") : PSTR("SONG")), NI_DIM, bg, 4);
  const char* st = PSTR("");
  uint16_t sc = NI_DIM;
  if (useqEngine.mutePending(t)) { st = PSTR("WAIT"); sc = NI_YEL; }
  else if (k.flags & USEQ_TRK_MUTE) { st = PSTR("MUTED"); sc = NI_RED; }
  else if (k.flags & USEQ_TRK_SOLO) { st = PSTR("SOLO"); sc = NI_YEL; }
  ni_tx(c.stat, NI_ID_X + 6, y + 36, st, sc, bg, 5);

  // ring of the 16 steps around the play position: only changed dots
  int16_t step;
  const uint8_t p = ni_trk_pattern(t, step);
  uint32_t key = useq_hash_u32(useq_hash_u32(2166136261UL, p), (uint32_t)(step + 1));
  if (p != USEQ_NONE) key = useq_hash_u32(key, useqStore.version(p));
  key = useq_hash_u32(useq_hash_u32(key, k.flags), acc);
  if (c.dotOk && key == c.ringKey) return;
  c.ringKey = key;
  const uint8_t len = (p != USEQ_NONE) ? useqStore.header(p).length : 16;
  const uint8_t base = (step >= 0) ? (uint8_t)(step / 16 * 16) : 0;
  const uint16_t on = (k.flags & USEQ_TRK_MUTE) ? NI_DIM : acc;
  const int16_t cx = NI_ID_X + 62, cy = y + 25;
  for (uint8_t i = 0; i < 16; i++) {
    const uint8_t s = base + i;
    uint16_t col;
    if (p == USEQ_NONE || s >= len) col = NI_CARD_HI;
    else if (step >= 0 && s == step) col = NI_WHITE;
    else col = ni_step_has_notes(p, s) ? on : NI_LINE;
    if (c.dotOk && c.dot[i] == col) continue;
    c.dot[i] = col;
    ni_dot(cx + NI_RC[i] * 16 / 64 - 1, cy - NI_RS[i] * 16 / 64 - 1, col, NI_CARD);
  }
  c.dotOk = true;
}

FLASHMEM static void ni_row_frames(uint8_t t, int16_t y, NiRowC& c)
{
  const bool sel = (t == ni_track) && !ni_tabs;
  const uint16_t acc = ni_accent(t);
  if (ni_view == NV_TRACKS) {
    ni_frame_c(c.fId, NI_ID_X, y, NI_ID_W, 50, sel && ni_col == 0 ? acc : NI_CARD);
    ni_frame_c(c.fIn, NI_IN_X, y, NI_IN_W, 50, sel && ni_col == 1 ? acc : NI_CARD);
    ni_frame_c(c.fSq, NI_SQ_X, y, NI_SQ_W, 50, sel && ni_col == 2 ? acc : NI_CARD);
  }
  else ni_frame_c(c.fId, NI_ID_X, y, NI_ID_W, 50, sel && ni_scol == 0 ? acc : NI_CARD);
}

FLASHMEM static void ni_row_instr(uint8_t t, int16_t y, NiRowC& c)
{
  const int16_t x = NI_IN_X;
  const uint16_t bg = NI_CARD, acc = ni_accent(t);
  NiParam hp[4];
  bool has[4];
  for (uint8_t k = 0; k < 4; k++) has[k] = ni_head_param(t, k, hp[k]);
  const uint8_t layout = has[0] ? 1 : 2;
  if (c.v.tr.layout != layout) {                        // another kind of instrument: clean card
    if (c.v.tr.layout) ug_fill(x + 1, y + 1, NI_IN_W - 2, 48, bg);
    c.v.tr.layout = layout;
    c.v.tr.name.h = c.v.tr.sub1.h = c.v.tr.sub2.h = 0;
    for (uint8_t k = 0; k < 4; k++) { c.v.tr.lab[k].h = c.v.tr.val[k].h = 0; c.v.tr.hb[k].ok = false; }
  }
  char b[20];
  ni_trk_name(t, b, sizeof b);
  ni_tx(c.v.tr.name, x + 6, y + 4, b, NI_WHITE, bg, 11);
  if (layout == 2) {
    ni_trk_sub(t, b, sizeof b);
    ni_tx(c.v.tr.sub1, x + 6, y + 17, b, NI_DIM, bg, 17);
    ni_tx(c.v.tr.sub2, x + 6, y + 30, ni_trk(t).device == USEQ_DEV_INTERNAL ? PSTR("PUSH: EDITOR") : PSTR(""), NI_LINE, bg, 17);
    return;
  }
  for (uint8_t k = 0; k < 4; k++) {
    const int16_t cx = x + 6 + (k & 1) * 56, cy = y + 15 + (k >> 1) * 17;
    char lab[10] = "", val[10] = "";
    int16_t fill = 0;
    if (has[k]) {
      np_label(hp[k], lab);
      const int16_t v = np_get(hp[k], t);
      np_fmt(hp[k], v, val);
      fill = (int16_t)(np_pm(hp[k], v) * 50 / 1000);
    }
    lab[4] = 0;
    val[4] = 0;
    char vv[6];
    snprintf(vv, sizeof vv, PSTR("%4.4s"), val);
    ni_tx(c.v.tr.lab[k], cx, cy, lab, NI_DIM, bg, 4);
    ni_tx(c.v.tr.val[k], cx + 26, cy, vv, NI_TXT, bg, 4);
    ni_hbar_c(c.v.tr.hb[k], cx, cy + 10, 50, 3, fill, acc, NI_LINE);
  }
}

FLASHMEM static void ni_row_seq(uint8_t t, int16_t y, NiRowC& c)
{
  const int16_t x = NI_SQ_X;
  const uint16_t bg = NI_CARD, acc = ni_accent(t);
  int16_t step;
  const uint8_t p = ni_trk_pattern(t, step);
  const UseqTrack& k = ni_trk(t);
  const uint8_t cnt = useqEngine.noteOnCount(t);
  char b[20];
  const uint8_t len = p != USEQ_NONE ? useqStore.header(p).length : 0;
  if (k.mode == USEQ_TRACK_TAPE) strcpy(b, PSTR("TAPE"));
  else if (p == USEQ_NONE) strcpy(b, PSTR("NO PATTERN"));
  else if (k.mode == USEQ_TRACK_LIVE) sprintf(b, PSTR("LOOP %u ST"), (unsigned)len);
  else sprintf(b, PSTR("P%02u  %u ST"), (unsigned)p, (unsigned)len);
  ni_tx(c.v.tr.sq[0], x + 5, y + 4, b, p == USEQ_NONE ? NI_DIM : NI_WHITE, bg, 15);
  if (k.mode == USEQ_TRACK_PATTERN) {
    const uint8_t ch = ni_trk_chain(t);
    if (ch != USEQ_NONE) sprintf(b, PSTR("CHAIN %02X"), (unsigned)ch); else strcpy(b, PSTR("NOT IN SONG"));
  }
  else {
    for (uint8_t l = 0; l < 4; l++) b[l] = ((k.layerMute >> l) & 1) ? '-' : (char)('1' + l);
    strcpy(b + 4, PSTR(" LAYERS"));
  }
  ni_tx(c.v.tr.sq[1], x + 5, y + 15, b, NI_DIM, bg, 15);
  const bool kit = ni_trk_kit(t);
  if (kit) strcpy(b, PSTR("KIT"));
  else if (k.arp.enabled) snprintf(b, sizeof b, PSTR("ARP %s %s"), useq_arp_mode_name(k.arp.mode), useq_quantize_name(k.arp.rate));
  else strcpy(b, PSTR("ARP OFF"));
  ni_tx(c.v.tr.sq[2], x + 5, y + 26, b, k.arp.enabled && !kit ? acc : NI_DIM, bg, 15);
  if (useq_running() && cnt) {
    char n[6];
    useq_ui_last_note_label(t, n);
    snprintf(b, sizeof b, PSTR("NOTE %s"), n);
  }
  else if (k.transpose) sprintf(b, PSTR("TRANSP %+d"), k.transpose);
  else b[0] = 0;
  ni_tx(c.v.tr.sq[3], x + 5, y + 36, b, NI_TXT, bg, 15);
  const int16_t pw = NI_SQ_W - 10;
  ni_hbar_c(c.v.tr.prog, x + 5, y + 46, pw, 2, (len && step >= 0) ? (int16_t)((step + 1) * pw / len) : 0, acc, NI_LINE);
}

FLASHMEM static void ni_row_strip(uint8_t t, int16_t y, NiRowC& c)
{
  const uint16_t acc = ni_accent(t);
  for (uint8_t k = 0; k < 6; k++) {
    const int16_t x = NI_STRIP_X + k * NI_STRIP_W;
    const uint8_t f = NI_STRIP[k];
    const bool ok = ni_strip_ok(t, f);
    const bool sel = (t == ni_track) && !ni_tabs && ni_scol == k + 1;
    const NiParam p = { NP_TRK, f, 0 };
    const int16_t v = ok ? ni_tf_get(t, f) : 0;
    ni_frame_c(c.v.st.fk[k], x, y, NI_STRIP_W - 2, 50, sel ? acc : NI_CARD);
    if (ok) ni_knob(c.v.st.kn[k], x + 17, y + 15, 10, np_pm(p, v), np_cpm(p), acc, NI_CARD_HI, NI_CARD);
    else ni_knob(c.v.st.kn[k], x + 17, y + 15, 10, 0, -1, NI_LINE, NI_CARD, NI_CARD);
    char b[10];
    strlcpy(b, NI_TF[f].label, 6);
    ni_tx_c(c.v.st.kl[k], x + 17, y + 30, b, NI_DIM, NI_CARD, 5);
    if (ok) np_fmt(p, v, b); else strcpy(b, PSTR("--"));
    b[5] = 0;
    if (sel && global_edit_state) ni_tx_c(c.v.st.kv[k], x + 17, y + 40, b, NI_BG, acc, 5);
    else ni_tx_c(c.v.st.kv[k], x + 17, y + 40, b, NI_TXT, NI_CARD, 5);
  }
}

FLASHMEM static void ni_draw_row(uint8_t slot)
{
  const uint8_t t = ni_scroll + slot;
  if (t >= USEQ_NUM_TRACKS) return;
  const int16_t y = ni_row_y(slot);
  NiRowC& c = ni_rc[slot];
  if (!c.ok) {                                     // blank screen: the cards
    memset(&c, 0, sizeof(c));
    ni_card(NI_ID_X, y, NI_ID_W, 50, NI_CARD);
    if (ni_view == NV_TRACKS) {
      ni_card(NI_IN_X, y, NI_IN_W, 50, NI_CARD);
      ni_card(NI_SQ_X, y, NI_SQ_W, 50, NI_CARD);
    }
    else {
      for (uint8_t k = 0; k < 6; k++) {
        ni_card(NI_STRIP_X + k * NI_STRIP_W, y, NI_STRIP_W - 2, 50, NI_CARD);
        c.v.st.kn[k].st = 1;
        c.v.st.kn[k].bg = NI_CARD;
      }
    }
    c.ok = true;
  }
  ni_row_idblock(t, y, c);
  ni_row_frames(t, y, c);
  if (ni_view == NV_TRACKS) {
    ni_row_instr(t, y, c);
    ni_row_seq(t, y, c);
  }
  else ni_row_strip(t, y, c);
  // activity meter, in 7 steps
  ni_vbar_c(c.meter, NI_MT_X, y + 4, 5, 42, (int16_t)(ni_meter[t] * 7 / 256) * 6, ni_accent(t), NI_LINE);
}

FLASHMEM static void ni_draw_scrollbar()
{
  if (ni_sb_drawn == ni_scroll) return;
  const int16_t h = NI_ROWS * NI_ROW_H - 2;
  const int16_t bh = h * NI_ROWS / USEQ_NUM_TRACKS;
  if (ni_sb_drawn < 0) {
    ug_fill(316, NI_CONT_Y, 3, h, NI_BG);
    ug_fill(317, NI_CONT_Y, 1, h, NI_LINE);
  }
  else {                                          // erase the old thumb
    const int16_t oy = NI_CONT_Y + h * ni_sb_drawn / USEQ_NUM_TRACKS;
    ug_fill(316, oy, 3, bh, NI_BG);
    ug_fill(317, oy, 1, bh, NI_LINE);
  }
  ug_fill(316, NI_CONT_Y + h * ni_scroll / USEQ_NUM_TRACKS, 3, bh, NI_DIM);
  ni_sb_drawn = ni_scroll;
}

// everything of the list that changed (caches decide)
FLASHMEM static void ni_draw_list()
{
  for (uint8_t s = 0; s < NI_ROWS; s++) ni_draw_row(s);
  ni_draw_scrollbar();
}

FLASHMEM static void ni_keep_visible()
{
  if (ni_track < ni_scroll) ni_scroll = ni_track;
  if (ni_track >= ni_scroll + NI_ROWS) ni_scroll = ni_track - NI_ROWS + 1;
}

FLASHMEM static void ni_list_sel_changed(uint8_t oldTrack)
{
  (void)oldTrack;
  ni_keep_visible();
  ni_draw_list();
}

FLASHMEM static void ni_meters_tick()
{
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) {
    const uint8_t c = useqEngine.noteOnCount(t);
    if (c != ni_lastcnt[t]) { ni_lastcnt[t] = c; ni_meter[t] = 255; }
    else if (ni_meter[t] > 12) ni_meter[t] -= 12;
    else ni_meter[t] = 0;
  }
}

/* =====================================================================
 *  TRACK PAGE
 * ===================================================================== */
FLASHMEM static uint8_t ni_page() { return ni_tcur / ni_per_page(); }
FLASHMEM static uint8_t ni_pages() { return ni_np ? (uint8_t)((ni_np + ni_per_page() - 1) / ni_per_page()) : 1; }

FLASHMEM static void ni_cell_xy(uint8_t j, int16_t& x, int16_t& y)
{
  const NiGridL& g = ni_gl();
  x = 2 + (int16_t)(j % g.cols) * (g.cw + g.gap);
  y = NI_GRID_Y + (int16_t)(j / g.cols) * (g.ch + g.gap);
}

// a point inside cell j of the current layout
FLASHMEM static bool ni_cell_hit(uint8_t j, int16_t x, int16_t y)
{
  int16_t cx, cy;
  ni_cell_xy(j, cx, cy);
  return x >= cx && x < cx + ni_gl().cw && y >= cy && y < cy + ni_gl().ch;
}

static const char NI_SUBN[2][4][11] PROGMEM = {
  { "SOUND", "SEQUENCE", "INSTRUMENT", "EDITOR" },
  { "SOUND", "SEQUENCE", "PATTERN", "SETUP" }
};

// the Dexed instance a track plays, -1 if none
FLASHMEM static int8_t ni_trk_dx(uint8_t t)
{
  const uint8_t ins = ni_trk_ins(t);
  if (ins >= USEQ_INS_DX1 && ins <= USEQ_INS_DX4 && ins - USEQ_INS_DX1 < NUM_DEXED) return (int8_t)(ins - USEQ_INS_DX1);
  return -1;
}

// the sub tab bar: SOUND, SEQUENCE, two links, and FAV on the SOUND page of a Dexed track
FLASHMEM static uint8_t ni_sub_count() { return (ni_tsub == 0 && ni_trk_dx(ni_track) >= 0) ? 5 : 4; }
FLASHMEM static const char* ni_sub_name(uint8_t i) { return i < 4 ? NI_SUBN[ni_tsub][i] : PSTR("FAV"); }

FLASHMEM static int16_t ni_sub_x(uint8_t i)
{
  int16_t x = 2;
  for (uint8_t k = 0; k < i; k++) x += (int16_t)strlen(ni_sub_name(k)) * 6 + 13;
  return x;
}

// what the track page shows on screen
struct NiCellC { NiTxt lab, val; NiKnob kn; NiCol fr; bool used; };   // ordered for the least padding (RAM1)
static NiCellC ni_cells[NI_MAX_PER_PAGE];
static int16_t ni_gsb_drawn = -1;           // grid scrollbar: drawn thumb position (-1: none)
static bool    ni_grid_msg = false;          // the "no parameters" card is shown

static struct {
  bool lok, rok;                             // left / right header card built
  uint8_t track, sub;
  NiTxt trk, muted, name, sub1, ptitle;
  uint16_t pc[64]; bool pok; uint32_t pkey;
} ni_hd;

static struct {
  bool ok;
  uint8_t sub, n;
  uint8_t st[5];
  NiTxt page;
} ni_sbar;

FLASHMEM static void ni_draw_subbar()
{
  const uint16_t acc = ni_accent(ni_track);
  const uint8_t cnt = ni_sub_count();
  if (ni_tbarcur >= cnt) ni_tbarcur = cnt - 1;
  if (!ni_sbar.ok || ni_sbar.sub != ni_tsub || ni_sbar.n != cnt) {   // other labels: build the bar
    ug_fill(0, 78, NI_W - 40, 14, NI_BG);
    const bool pageOk = ni_sbar.ok;
    NiTxt page = ni_sbar.page;
    memset(&ni_sbar, 0, sizeof(ni_sbar));
    memset(ni_sbar.st, 0xFF, sizeof(ni_sbar.st));
    if (pageOk) ni_sbar.page = page;               // the page number is not covered
    ni_sbar.ok = true;
    ni_sbar.sub = ni_tsub;
    ni_sbar.n = cnt;
  }
  const int8_t dx = ni_trk_dx(ni_track);
  for (uint8_t i = 0; i < cnt; i++) {
    const bool act = (i == ni_tsub);
    const bool foc = ni_tbar && !ni_tabs && i == ni_tbarcur;
    const bool fav = (i == 4) && dx >= 0 && ni_is_fav((uint8_t)dx);
    const uint8_t st = (act ? 1 : 0) | (foc ? 2 : 0) | (fav ? 4 : 0);
    if (ni_sbar.st[i] == st) continue;
    ni_sbar.st[i] = st;
    const char* n = ni_sub_name(i);
    const int16_t x = ni_sub_x(i), w = (int16_t)strlen(n) * 6 + 10;
    if (i == 4) {                                   // FAV: filled while the voice is a favourite
      const uint16_t bg = fav ? acc : NI_BG;
      ug_fill(x, 79, w, 12, bg);
      ug_text(x + 5, 81, n, fav ? NI_BG : acc, bg);
      ni_frame(x, 79, w, 12, foc ? NI_WHITE : acc);
      continue;
    }
    const uint16_t bg = act ? NI_CARD_HI : NI_BG;
    ug_fill(x, 79, w, 12, bg);
    ug_text(x + 5, 81, n, act ? NI_WHITE : (i >= 2 ? acc : NI_DIM), bg);
    if (act) ug_fill(x + 5, 89, w - 10, 1, acc);
    if (foc) ni_frame(x, 79, w, 12, acc);
  }
  char b[8];
  snprintf(b, sizeof b, PSTR("%u/%u"), (unsigned)(ni_page() + 1), (unsigned)ni_pages());
  char rb[8];
  snprintf(rb, sizeof rb, PSTR("%5s"), b);
  ni_tx(ni_sbar.page, NI_W - 4 - 30, 81, rb, NI_DIM, NI_BG, 5);
}

FLASHMEM static void ni_draw_cell(uint8_t j)
{
  const NiGridL& g = ni_gl();
  const uint8_t i = (uint8_t)(ni_page() * ni_per_page() + j);
  int16_t x, y;
  ni_cell_xy(j, x, y);
  NiCellC& c = ni_cells[j];
  if (i >= ni_np) {                                 // no knob here (any more)
    if (c.used) { ug_fill(x, y, g.cw, g.ch, NI_BG); c.used = false; }
    return;
  }
  if (!c.used) {
    ni_card(x, y, g.cw, g.ch, NI_CARD);
    memset(&c, 0, sizeof(c));
    c.used = true;
    c.kn.st = 1;
    c.kn.bg = NI_CARD;
  }
  const NiParam& p = ni_p[i];
  const int16_t v = np_get(p, ni_track);
  const bool sel = (i == ni_tcur) && !ni_tbar && !ni_tabs && !ni_pk;
  const uint16_t acc = ni_accent(ni_track);
  ni_knob(c.kn, x + g.cw / 2, y + g.ky, g.kr, np_pm(p, v), np_cpm(p), acc, NI_CARD_HI, NI_CARD);
  // the texts first, the selection frame last: a text (padded to its full width) that is
  // redrawn paints over the frame's columns, so the frame is drawn again after it.
  // Both texts start one pixel inside the frame (x + 1).
  char b[12];
  bool drawn = false;
  np_label(p, b);
  b[g.lchars] = 0;
  drawn |= ni_tx_c(c.lab, x + 1 + g.lchars * 3, y + g.ly, b, sel ? acc : NI_DIM, NI_CARD, g.lchars);
  np_fmt(p, v, b);
  b[7] = 0;
  // edit mode: the value as an inverted field
  const int16_t vx = x + g.cw / 2 + 1;
  if (sel && global_edit_state) drawn |= ni_tx_c(c.val, vx, y + g.vy, b, NI_BG, acc, 7);
  else drawn |= ni_tx_c(c.val, vx, y + g.vy, b, NI_WHITE, NI_CARD, 7);
  if (drawn) c.fr.ok = false;
  ni_frame_c(c.fr, x, y, g.cw, g.ch, sel ? acc : NI_CARD);
}

// compact layout: a scrollbar at the right while there are more knobs than fit on one page
FLASHMEM static void ni_draw_grid_sbar()
{
  const NiGridL& g = ni_gl();
  const int16_t h = g.rows * g.ch + (g.rows - 1) * g.gap;
  const uint8_t pages = ni_pages();
  const int16_t pos = (g.sbar && pages > 1) ? ni_page() : -1;
  if (pos == ni_gsb_drawn) return;
  ug_fill(NI_GSB_X, NI_GRID_Y, NI_GSB_W, h, NI_BG);
  ni_gsb_drawn = pos;
  if (pos < 0) return;
  ug_fill(NI_GSB_X + 1, NI_GRID_Y, 1, h, NI_LINE);  // track
  const int16_t th = h / pages;
  ug_fill(NI_GSB_X, NI_GRID_Y + pos * h / pages, NI_GSB_W, th, NI_DIM);
}

// everything of the knob grid that changed (caches decide)
FLASHMEM static void ni_draw_grid()
{
  if (ni_np == 0) {
    if (ni_grid_msg) return;
    ug_fill(0, NI_GRID_Y, NI_W, NI_HINT_Y - 1 - NI_GRID_Y, NI_BG);
    for (uint8_t j = 0; j < NI_MAX_PER_PAGE; j++) ni_cells[j].used = false;
    ni_gsb_drawn = -1;
    const int16_t h = ni_gl().rows * ni_gl().ch + (ni_gl().rows - 1) * ni_gl().gap;
    ni_card(2, NI_GRID_Y, NI_W - 4, h, NI_CARD);
    ni_text_c(NI_W / 2, NI_GRID_Y + h / 2 - 11, PSTR("NO QUICK PARAMETERS"), NI_DIM, NI_CARD, 22);
    ni_text_c(NI_W / 2, NI_GRID_Y + h / 2 + 3, PSTR("OPEN THE EDITOR ABOVE"), NI_DIM, NI_CARD, 22);
    ni_grid_msg = true;
    return;
  }
  if (ni_grid_msg) {
    ug_fill(0, NI_GRID_Y, NI_W, NI_HINT_Y - 1 - NI_GRID_Y, NI_BG);
    ni_grid_msg = false;
  }
  for (uint8_t j = 0; j < ni_per_page(); j++) ni_draw_cell(j);
  ni_draw_grid_sbar();
}

// switch between the large (2 x 6) and the compact (3 x 7) knob grid
FLASHMEM static void ni_toggle_grid()
{
  configuration.sys.ni_compact_grid = !configuration.sys.ni_compact_grid;
  save_sys_flag = true;                           // stored with the system settings
  save_sys = 0;
  ug_fill(0, NI_GRID_Y, NI_W, NI_HINT_Y - 1 - NI_GRID_Y, NI_BG);
  for (uint8_t j = 0; j < NI_MAX_PER_PAGE; j++) ni_cells[j].used = false;
  ni_gsb_drawn = -1;
  ni_grid_msg = false;
  ni_draw_subbar();                               // page number: other page count
  ni_draw_grid();
}

// header: name card (left), output scope / pattern (right)
FLASHMEM static void ni_draw_tp_head()
{
  const uint8_t t = ni_track;
  const uint16_t acc = ni_accent(t);
  if (!ni_hd.lok || ni_hd.track != t) {
    ni_card(2, 20, 156, 56, NI_CARD);
    ug_fill(2, 22, 2, 52, acc);
    ni_hd.trk.h = ni_hd.muted.h = ni_hd.name.h = ni_hd.sub1.h = 0;
    ni_hd.lok = true;
    ni_hd.rok = false;
    ni_hd.track = t;
  }
  if (!ni_hd.rok || ni_hd.sub != ni_tsub) {
    ni_card(161, 20, 157, 56, NI_CARD);
    unregisterScope();
    if (ni_tsub == 0) {
      ug_text(167, 24, PSTR("OUTPUT"), NI_DIM, NI_CARD);
      ug_fill(166, 34, 147, 38, COLOR_BACKGROUND);
      registerScope(166, 34, 147, 38);
    }
    ni_hd.ptitle.h = 0;
    ni_hd.pok = false;
    ni_hd.rok = true;
    ni_hd.sub = ni_tsub;
  }
  char l[4], b[24];
  ni_trk_label(t, l);
  const UseqTrack& k = ni_trk(t);
  snprintf(b, sizeof b, PSTR("TRACK %s  %s"), l,
    k.mode == USEQ_TRACK_LIVE ? PSTR("LIVE") : (k.mode == USEQ_TRACK_TAPE ? PSTR("TAPE") : PSTR("SONG")));
  ni_tx(ni_hd.trk, 9, 24, b, NI_DIM, NI_CARD, 18);
  ni_tx(ni_hd.muted, 120, 24, (k.flags & USEQ_TRK_MUTE) ? PSTR("MUTED") : PSTR(""), NI_RED, NI_CARD, 5);
  ni_trk_name(t, b, 12);
  ni_tx(ni_hd.name, 9, 35, b, acc, NI_CARD, 11, true);
  ni_trk_sub(t, b, 24);
  ni_tx(ni_hd.sub1, 9, 56, b, NI_TXT, NI_CARD, 23);
}

// SEQ: the steps of the track's pattern (64 at most), with the play position
FLASHMEM static void ni_draw_tp_pattern()
{
  if (ni_tsub != 1 || !ni_hd.rok) return;
  const uint8_t t = ni_track;
  int16_t step;
  const uint8_t p = ni_trk_pattern(t, step);
  uint32_t key = useq_hash_u32(useq_hash_u32(2166136261UL, p), (uint32_t)(step + 1));
  if (p != USEQ_NONE) key = useq_hash_u32(key, useqStore.version(p));
  if (ni_hd.pok && key == ni_hd.pkey) return;
  ni_hd.pkey = key;
  const uint16_t acc = ni_accent(t);
  char b[26];
  const uint8_t len = p != USEQ_NONE ? useqStore.header(p).length : 0;
  if (p == USEQ_NONE) strcpy(b, PSTR("NO PATTERN"));
  else snprintf(b, sizeof b, PSTR("PATTERN %02u  %u STEPS"), (unsigned)p, (unsigned)len);
  ni_tx(ni_hd.ptitle, 167, 24, b, NI_DIM, NI_CARD, 23);
  const uint8_t base = (step >= 64) ? (uint8_t)(step / 64 * 64) : 0;
  for (uint8_t i = 0; i < 64; i++) {               // only the squares that changed
    const uint8_t s = base + i;
    uint16_t c;
    if (p == USEQ_NONE || s >= len) c = NI_BG;
    else if (step >= 0 && s == step) c = NI_WHITE;
    else if (ni_step_has_notes(p, s)) c = acc;
    else c = (i % 4 == 0) ? NI_CARD_HI : NI_LINE;
    if (ni_hd.pok && ni_hd.pc[i] == c) continue;
    ni_hd.pc[i] = c;
    ug_fill(167 + (i % 16) * 9, 36 + (i / 16) * 9, 7, 7, c);
  }
  ni_hd.pok = true;
}

FLASHMEM static void ni_draw_track_page()
{
  ni_draw_tp_head();
  ni_draw_tp_pattern();
  ni_draw_subbar();
  ni_draw_grid();
}

/* --- jumps to the existing pages ----------------------------------- */
FLASHMEM static void ni_jump(LCDML_FuncPtr_pu8 fn)
{
  ni_open = false;
  unregisterScope();
  LCDML.OTHER_jumpToFunc(fn);
}

FLASHMEM static void ni_open_seq(uint8_t tab)
{
  ni_open = false;
  unregisterScope();
  useq_open_page(tab);
}

// the full editor of the track's instrument
FLASHMEM static void ni_open_editor(uint8_t t)
{
  const UseqTrack& k = ni_trk(t);
  if (k.device != USEQ_DEV_INTERNAL) {
#if defined MUSIKANDMORE
    if (k.device == USEQ_DEV_CV) { ni_jump(UI_func_cv_page); return; }
#endif
    ni_jump(UI_func_midi_channels);
    return;
  }
  switch (k.instrument) {
  case USEQ_INS_DX1: case USEQ_INS_DX2: case USEQ_INS_DX3: case USEQ_INS_DX4:
    if (k.instrument - USEQ_INS_DX1 < NUM_DEXED) selected_instance_id = k.instrument - USEQ_INS_DX1;
    ni_jump(UI_func_voice_select);
    return;
  case USEQ_INS_EPIANO: ni_jump(UI_func_epiano); return;
  case USEQ_INS_MSYNTH1: case USEQ_INS_MSYNTH2:
    microsynth_selected_instance = k.instrument - USEQ_INS_MSYNTH1;
    ni_jump(UI_func_microsynth);
    return;
  case USEQ_INS_BRAIDS: ni_jump(UI_func_braids); return;
  case USEQ_INS_MSP1: case USEQ_INS_MSP2:
    seq.active_multisample = k.instrument - USEQ_INS_MSP1;
    ni_jump(UI_func_MultiSamplePlay);
    return;
  case USEQ_INS_SLICES: ni_jump(UI_func_slice_editor); return;
  case USEQ_INS_GRANULAR: ni_jump(UI_func_granular); return;
  case USEQ_INS_TRIO: case USEQ_INS_ANALOG: as_inst = 0; ni_jump(UI_func_analog_synths); return;
  case USEQ_INS_TRIO2: case USEQ_INS_ANALOG2: as_inst = 1; ni_jump(UI_func_analog_synths); return;
  case USEQ_INS_DRUM: ni_jump(UI_func_drums); return;
  case USEQ_INS_SYNTHDRUMS: ni_jump(UI_func_synth_drums); return;
  }
}

// the sequencer's editor for the track's pattern
FLASHMEM static void ni_open_pattern(uint8_t t)
{
  int16_t step;
  const uint8_t p = ni_trk_pattern(t, step);
  useqSel.track = t;
  if (p != USEQ_NONE) {
    useqSel.pattern = p;
    ni_open_seq(USEQ_TAB_PATT);
  }
  else ni_open_seq(useq_is_live_track(t) ? USEQ_TAB_LIVE : USEQ_TAB_SONG);
}

FLASHMEM static void ni_open_setup(uint8_t t)
{
  useqSel.track = t;
  useq_track_view_select_track();
  ni_open_seq(USEQ_TAB_TRACK);
}

/* =====================================================================
 *  INSTRUMENT PICKER (overlay)
 * ===================================================================== */
struct NiPick { uint8_t dev, ins; };
static NiPick  ni_pkl[20];
static uint8_t ni_pkn = 0, ni_pkscroll = 0;
static const char NI_PKCAT[5][8] PROGMEM = { "SYNTHS", "DRUMS", "SAMPLES", "MIDI", "CV" };
enum : int16_t { NI_PK_X = 12, NI_PK_Y = 21, NI_PK_W = 296, NI_PK_H = 205, NI_PK_ROWH = 17, NI_PK_ROWS = 9 };

FLASHMEM static void ni_pk_build()
{
  ni_pkn = 0;
  switch (ni_pkcat) {
  case 0: {
    static const uint8_t s[] PROGMEM = {
      USEQ_INS_DX1, USEQ_INS_DX2, USEQ_INS_DX3, USEQ_INS_DX4, USEQ_INS_EPIANO,
      USEQ_INS_MSYNTH1, USEQ_INS_MSYNTH2, USEQ_INS_BRAIDS, USEQ_INS_TRIO, USEQ_INS_TRIO2,
      USEQ_INS_ANALOG, USEQ_INS_ANALOG2,
#ifdef GRANULAR
      USEQ_INS_GRANULAR,
#endif
    };
    for (uint8_t i = 0; i < sizeof(s); i++) {
      if (s[i] >= USEQ_INS_DX1 && s[i] <= USEQ_INS_DX4 && s[i] - USEQ_INS_DX1 >= NUM_DEXED) continue;
      ni_pkl[ni_pkn++] = { USEQ_DEV_INTERNAL, s[i] };
    }
    break;
  }
  case 1:
    ni_pkl[ni_pkn++] = { USEQ_DEV_INTERNAL, USEQ_INS_DRUM };
    ni_pkl[ni_pkn++] = { USEQ_DEV_INTERNAL, USEQ_INS_SYNTHDRUMS };
    ni_pkl[ni_pkn++] = { USEQ_DEV_INTERNAL, USEQ_INS_SLICES };
    break;
  case 2:
    ni_pkl[ni_pkn++] = { USEQ_DEV_INTERNAL, USEQ_INS_MSP1 };
    ni_pkl[ni_pkn++] = { USEQ_DEV_INTERNAL, USEQ_INS_MSP2 };
    break;
  case 3:
    ni_pkl[ni_pkn++] = { USEQ_DEV_MIDI_USB, 0 };
    ni_pkl[ni_pkn++] = { USEQ_DEV_MIDI_DIN, 0 };
    ni_pkl[ni_pkn++] = { USEQ_DEV_MIDI_INT, 0 };
    break;
  default:
    ni_pkl[ni_pkn++] = { USEQ_DEV_CV, 0 };
    break;
  }
  if (ni_pkcur >= ni_pkn) ni_pkcur = ni_pkn ? ni_pkn - 1 : 0;
}

FLASHMEM static bool ni_pk_is_current(const NiPick& e)
{
  const UseqTrack& k = ni_trk(ni_track);
  if (e.dev != k.device) return false;
  return e.dev != USEQ_DEV_INTERNAL || e.ins == k.instrument;
}

// "T1 T4 L2": other tracks that play this instrument
FLASHMEM static void ni_pk_users(const NiPick& e, char* b, uint8_t n)
{
  b[0] = 0;
  uint8_t len = 0, cnt = 0;
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) {
    if (t == ni_track) continue;
    const UseqTrack& k = ni_trk(t);
    if (k.device != e.dev || (e.dev == USEQ_DEV_INTERNAL && k.instrument != e.ins)) continue;
    if (++cnt > 3) { if (len + 2 < n) { b[len++] = '+'; b[len] = 0; } break; }
    char l[4];
    ni_trk_label(t, l);
    len += (uint8_t)snprintf(b + len, n - len, useq_is_live_track(t) ? PSTR("%s ") : PSTR("T%s "), l);
    if (len >= n - 1) break;
  }
}

// what a picker row shows; no background fills: fixed-width text fields,
// a frame and a marker show the selection
struct NiPkRowC { bool ok; NiTxt name, desc, info; NiCol fr, mark; };
static NiPkRowC ni_pkr[NI_PK_ROWS];
static uint8_t  ni_pkcst[5];               // drawn category tabs: 1 active, 0 not, 0xFF unknown

FLASHMEM static void ni_pk_draw_row(uint8_t r)
{
  const int16_t x = NI_PK_X + 6, y = NI_PK_Y + 36 + (int16_t)r * NI_PK_ROWH, w = NI_PK_W - 12;
  const uint8_t i = ni_pkscroll + r;
  NiPkRowC& c = ni_pkr[r];
  const uint16_t acc = ni_accent(ni_track), bg = NI_CARD;
  const NiPick* e = i < ni_pkn ? &ni_pkl[i] : nullptr;
  const bool sel = e && i == ni_pkcur;
  const bool cur = e && ni_pk_is_current(*e);
  const char* name = PSTR("");
  const char* desc = PSTR("");
  char info[16] = "";
  uint16_t infoCol = NI_DIM;
  if (e) {
    name = e->dev == USEQ_DEV_INTERNAL ? useq_instrument_name(e->ins) : useq_device_name(e->dev);
    desc = e->dev == USEQ_DEV_INTERNAL ? ni_ins_desc(e->ins) : (e->dev == USEQ_DEV_CV ? PSTR("PITCH + GATE") : PSTR("EXTERNAL"));
    if (cur) { strcpy(info, PSTR("ON THIS TRACK")); infoCol = acc; }
    else ni_pk_users(*e, info, sizeof info);
  }
  char rinfo[16];
  snprintf(rinfo, sizeof rinfo, PSTR("%15s"), info);      // right aligned
  ni_frame_c(c.fr, x, y, w, NI_PK_ROWH - 1, sel ? acc : bg);
  ni_fill_c(c.mark, x + 2, y + 3, 2, NI_PK_ROWH - 7, sel ? acc : bg);
  ni_tx(c.name, x + 8, y + 4, name, sel ? NI_WHITE : NI_TXT, bg, 11);
  ni_tx(c.desc, x + 74, y + 4, desc, NI_DIM, bg, 12);
  ni_tx(c.info, x + w - 6 - 15 * 6, y + 4, rinfo, infoCol, bg, 15);
}

FLASHMEM static void ni_pk_draw_cats()
{
  const int16_t cw = (NI_PK_W - 12) / 5;
  const uint16_t acc = ni_accent(ni_track);
  for (uint8_t c = 0; c < 5; c++) {
    const uint8_t a = (c == ni_pkcat) ? 1 : 0;
    if (ni_pkcst[c] == a) continue;
    ni_pkcst[c] = a;
    const int16_t x = NI_PK_X + 6 + c * cw;
    ni_text_c(x + cw / 2 - 1, NI_PK_Y + 20, NI_PKCAT[c], a ? NI_WHITE : NI_DIM, NI_CARD, 7);
    ug_fill(x + 4, NI_PK_Y + 30, cw - 10, 2, a ? acc : NI_CARD);     // underline of the active one
  }
}

FLASHMEM static void ni_pk_keep_visible()
{
  if (ni_pkcur < ni_pkscroll) ni_pkscroll = ni_pkcur;
  if (ni_pkcur >= ni_pkscroll + NI_PK_ROWS) ni_pkscroll = ni_pkcur - NI_PK_ROWS + 1;
}

FLASHMEM static void ni_pk_draw_list()
{
  ni_pk_keep_visible();
  for (uint8_t r = 0; r < NI_PK_ROWS; r++) ni_pk_draw_row(r);
}

// a text field that shows only background (blank card)
FLASHMEM static void ni_tx_blank(NiTxt& k, uint8_t chars, uint16_t bg)
{
  char buf[24];
  if (chars > sizeof(buf) - 1) chars = sizeof(buf) - 1;
  memset(buf, ' ', chars);
  k.h = ni_txt_hash(buf, chars, bg, bg);
  if (k.h == 0) k.h = 1;
}

FLASHMEM static void ni_pk_draw()
{
  ni_card(NI_PK_X - 1, NI_PK_Y - 1, NI_PK_W + 2, NI_PK_H + 2, NI_LINE);
  ni_card(NI_PK_X, NI_PK_Y, NI_PK_W, NI_PK_H, NI_CARD);
  char l[4], b[32];
  ni_trk_label(ni_track, l);
  snprintf(b, sizeof b, PSTR("TRACK %s"), l);
  ug_text(NI_PK_X + 8, NI_PK_Y + 5, b, NI_DIM, NI_CARD);
  ug_text(NI_PK_X + 62, NI_PK_Y + 5, PSTR("INSERT INSTRUMENT"), NI_WHITE, NI_CARD);
  // the card is blank now: inactive tabs and empty rows need no drawing
  memset(ni_pkcst, 0xFF, sizeof(ni_pkcst));
  for (uint8_t r = 0; r < NI_PK_ROWS; r++) {
    NiPkRowC& c = ni_pkr[r];
    c.ok = true;
    c.fr.c = c.mark.c = NI_CARD; c.fr.ok = c.mark.ok = true;
    ni_tx_blank(c.name, 11, NI_CARD);
    ni_tx_blank(c.desc, 12, NI_CARD);
    ni_tx_blank(c.info, 15, NI_CARD);
  }
  ni_pk_draw_cats();
  ni_pk_draw_list();
}

FLASHMEM static void ni_pk_open()
{
  // start on the category of the current instrument
  const UseqTrack& k = ni_trk(ni_track);
  ni_pkcat = 0;
  if (k.device == USEQ_DEV_CV) ni_pkcat = 4;
  else if (k.device != USEQ_DEV_INTERNAL) ni_pkcat = 3;
  else if (k.instrument == USEQ_INS_DRUM || k.instrument == USEQ_INS_SYNTHDRUMS || k.instrument == USEQ_INS_SLICES) ni_pkcat = 1;
  else if (k.instrument == USEQ_INS_MSP1 || k.instrument == USEQ_INS_MSP2) ni_pkcat = 2;
  ni_pk_build();
  ni_pkcur = 0;
  for (uint8_t i = 0; i < ni_pkn; i++) if (ni_pk_is_current(ni_pkl[i])) ni_pkcur = i;
  ni_pkscroll = 0;
  ni_pk = true;
  global_edit_state = false;
  unregisterScope();
  ni_pk_draw();
  ni_draw_hint(true);
}

FLASHMEM static void ni_redraw_all();

FLASHMEM static void ni_invalidate_content();
FLASHMEM static void ni_draw_view();

// restore only the area the picker covered (header, hint line and scrollbar stay)
FLASHMEM static void ni_pk_close()
{
  ni_pk = false;
  if (!ni_open) return;
  ug_fill(NI_PK_X - 1, NI_PK_Y - 1, NI_PK_W + 2, NI_PK_H + 2, NI_BG);
  ni_invalidate_content();
  ni_draw_view();
  ni_draw_hint(false);
}

FLASHMEM static void ni_pk_assign()
{
  if (ni_pkcur >= ni_pkn) return;
  const NiPick& e = ni_pkl[ni_pkcur];
  UseqTrack& k = ni_trk(ni_track);
  useq_input_all_off();
  k.device = e.dev;
  if (e.dev == USEQ_DEV_INTERNAL) k.instrument = e.ins;
  useqEngine.refreshTrack(ni_track);
  ni_tcur = 0;
  ni_build(ni_track);
  ni_msg(PSTR("INSTRUMENT CHANGED"));
  ni_pk_close();
}

FLASHMEM static void ni_pk_cat(int8_t d)
{
  const int8_t c = (int8_t)ni_pkcat + d;
  if (c < 0 || c > 4) return;
  ni_pkcat = (uint8_t)c;
  ni_pkcur = 0;
  ni_pkscroll = 0;
  ni_pk_build();
  ni_pk_draw_cats();
  ni_pk_draw_list();
}

FLASHMEM static void ni_pk_move(int8_t d)
{
  const int16_t c = (int16_t)ni_pkcur + d;
  if (c < 0 || c >= ni_pkn) return;
  ni_pkcur = (uint8_t)c;
  ni_pk_draw_list();
}

/* =====================================================================
 *  MENU: tiles for every page of the former text menu
 * ===================================================================== */
typedef void (*NiFn)(uint8_t);
struct NiTile { char name[13]; uint8_t sec; NiFn fn; };

static const char NI_SECN[][20] PROGMEM = {
  "PROJECT", "INSTRUMENTS", "DEXED", "EFFECTS + MIXER", "SEQUENCER + TOOLS", "MIDI + SYSEX", "SYSTEM", "EXTRAS"
};

static const NiTile NI_TILES[] PROGMEM = {
  { "LOAD PERF",    0, UI_func_load_performance },
  { "SAVE PERF",    0, UI_func_save_performance },
  { "NAME PERF",    0, UI_func_set_performance_name },
  { "FILE MANAGER", 0, UI_func_file_manager },
  { "E-PIANO",      1, UI_func_epiano },
  { "MICROSYNTH",   1, UI_func_microsynth },
  { "BRAIDS",       1, UI_func_braids },
  { "GRANULAR",     1, UI_func_granular },
  { "ANALOG SYNTH", 1, UI_func_analog_synths },
  { "MULTISAMPLE",  1, UI_func_MultiSamplePlay },
  { "DRUMS",        1, UI_func_drums },
  { "SYNTH DRUMS",  1, UI_func_synth_drums },
  { "NOISEMAKER",   1, UI_func_noisemaker },
  { "SELECT VOICE", 2, UI_func_voice_select },
  { "EDIT VOICE",   2, UI_func_voice_editor },
  { "AUDIO",        2, UI_func_dexed_audio },
  { "CONTROLLER",   2, UI_func_dexed_controllers },
  { "SETUP",        2, UI_func_dexed_setup },
  { "OPERATOR",     2, UI_handle_OP },
  { "SAVE VOICE",   2, UI_func_save_voice },
  { "NAME VOICE",   2, UI_func_set_voice_name },
  { "MIXER",        3, UI_func_mixer },
  { "DELAY+REVERB", 3, UI_func_master_effects },
  { "SIDECHAIN",    3, UI_func_sidechain },
  { "MULTIBAND",    3, UI_func_multiband_dynamics },
  { "SEQUENCER",    4, UI_func_unified_sequencer },
  { "SMART FILTER", 4, UI_func_smart_filter },
  { "VOICE ALLOC",  4, UI_func_voice_group_config },
  { "SLICE EDITOR", 4, UI_func_slice_editor },
  { "RECORDER",     4, UI_func_recorder },
  { "SMF PLAYER",   4, UI_func_midiplayer },
  { "RECV BANK",    5, UI_func_sysex_receive_bank },
  { "SEND BANK",    5, UI_func_sysex_send_bank },
  { "SEND VOICE",   5, UI_func_sysex_send_voice },
  { "NAME MSP",     5, UI_func_set_multisample_name },
  { "NAME BRAIDS",  5, UI_func_set_braids_name },
  { "STEREO/MONO",  6, UI_func_stereo_mono },
  { "MIDI CHANNEL", 6, UI_func_midi_channels },
  { "SOFT THRU",    6, UI_func_midi_soft_thru },
  { "MIDI MAPPING", 6, UI_func_custom_mappings },
  { "FAVORITES",    6, UI_func_favorites },
  { "STARTUP PERF", 6, UI_func_startup_performance },
  { "STARTUP PAGE", 6, UI_func_startup_page },
  { "BLUETOOTH",    6, UI_func_bluetooth_devices },
  { "SETTINGS",     6, UI_func_system_settings },
  { "INFO",         6, UI_func_information },
  { "AMBIENT",      7, UI_func_ambient_garden },
  { "TOUCH TEST",   7, UI_func_test_touchscreen },
  { "MUTE TEST",    7, UI_func_test_mute },
  { "PSRAM TEST",   7, UI_func_test_psram },
#if defined MUSIKANDMORE
  { "MIDI/CV",      7, UI_func_cv_page },
  { "ENC SETUP",    7, UI_func_encoder_address_setup },
  { "I2C SCANNER",  7, UI_func_i2c_scanner },
  { "MAM INFO",     7, UI_func_mam_info },
#endif
};
#define NI_NTILES ((uint8_t)(sizeof(NI_TILES) / sizeof(NI_TILES[0])))
enum : int16_t { NI_TILE_W = 77, NI_TILE_H = 20, NI_SEC_H = 12, NI_MENU_H = NI_HINT_Y - 1 - NI_CONT_Y };
static int16_t ni_mscroll = 0;

// virtual position of a tile (y from the top of the list), its row and column
FLASHMEM static void ni_tile_pos(uint8_t i, int16_t& y, uint8_t& col, uint8_t& row)
{
  int16_t yy = 0;
  uint8_t r = 0, c = 0, sec = 0xFF;
  for (uint8_t k = 0; k <= i; k++) {
    if (NI_TILES[k].sec != sec) {
      if (sec != 0xFF) { yy += NI_TILE_H + 2; r++; }
      sec = NI_TILES[k].sec;
      yy += NI_SEC_H;
      c = 0;
    }
    else if (++c == 4) { c = 0; yy += NI_TILE_H + 2; r++; }
  }
  y = yy; col = c; row = r;
}

FLASHMEM static void ni_draw_tile(uint8_t i)
{
  int16_t vy; uint8_t col, row;
  ni_tile_pos(i, vy, col, row);
  const int16_t y = NI_CONT_Y + vy - ni_mscroll;
  if (y < NI_CONT_Y || y + NI_TILE_H > NI_HINT_Y - 1) return;
  const int16_t x = 3 + col * (NI_TILE_W + 2);
  const bool sel = (i == ni_mcur) && !ni_tabs;
  const uint16_t acc = ni_accent(NI_TILES[i].sec);
  ni_card(x, y, NI_TILE_W, NI_TILE_H, sel ? NI_CARD_HI : NI_CARD);
  ug_fill(x + 1, y + 3, 2, NI_TILE_H - 6, acc);
  ni_text_c(x + NI_TILE_W / 2 + 3, y + 6, NI_TILES[i].name, sel ? NI_WHITE : NI_TXT, sel ? NI_CARD_HI : NI_CARD, 12);
  if (sel) ni_frame(x, y, NI_TILE_W, NI_TILE_H, acc);
}

FLASHMEM static void ni_draw_menu()
{
  // keep the selected tile visible
  int16_t vy; uint8_t col, row;
  ni_tile_pos(ni_mcur, vy, col, row);
  if (vy - NI_SEC_H < ni_mscroll) ni_mscroll = vy - NI_SEC_H;
  if (vy + NI_TILE_H > ni_mscroll + NI_MENU_H) ni_mscroll = vy + NI_TILE_H - NI_MENU_H;
  if (ni_mscroll < 0) ni_mscroll = 0;
  ug_fill(0, NI_CONT_Y, NI_W, NI_MENU_H, NI_BG);
  uint8_t sec = 0xFF;
  for (uint8_t i = 0; i < NI_NTILES; i++) {
    if (NI_TILES[i].sec != sec) {
      sec = NI_TILES[i].sec;
      ni_tile_pos(i, vy, col, row);
      const int16_t y = NI_CONT_Y + vy - NI_SEC_H - ni_mscroll;
      if (y >= NI_CONT_Y && y + 9 < NI_HINT_Y - 1) {
        ug_text(5, y + 2, NI_SECN[sec], NI_DIM, NI_BG);
        ug_fill(10 + (int16_t)strlen(NI_SECN[sec]) * 6, y + 5, NI_W - 16 - (int16_t)strlen(NI_SECN[sec]) * 6, 1, NI_LINE);
      }
    }
    ni_draw_tile(i);
  }
}

FLASHMEM static void ni_menu_move(int8_t d)
{
  const int16_t c = (int16_t)ni_mcur + d;
  if (c < 0 || c >= NI_NTILES) return;
  const int16_t old = ni_mscroll;
  const uint8_t prev = ni_mcur;
  ni_mcur = (uint8_t)c;
  int16_t vy; uint8_t col, row;
  ni_tile_pos(ni_mcur, vy, col, row);
  if (vy - NI_SEC_H < ni_mscroll || vy + NI_TILE_H > ni_mscroll + NI_MENU_H || old != ni_mscroll) ni_draw_menu();
  else { ni_draw_tile(prev); ni_draw_tile(ni_mcur); }
}

// up / down: the tile in the row above / below, nearest column
FLASHMEM static void ni_menu_vert(int8_t d)
{
  int16_t vy; uint8_t col, row;
  ni_tile_pos(ni_mcur, vy, col, row);
  int16_t best = -1;
  uint8_t bestDiff = 0xFF;
  for (uint8_t i = 0; i < NI_NTILES; i++) {
    int16_t y2; uint8_t c2, r2;
    ni_tile_pos(i, y2, c2, r2);
    if (r2 != row + d) continue;
    const uint8_t diff = (uint8_t)abs((int)c2 - (int)col);
    if (diff < bestDiff) { bestDiff = diff; best = i; }
  }
  if (best >= 0) ni_menu_move((int8_t)(best - ni_mcur));
  else if (d < 0) { ni_tabs = true; ni_tabcur = NT_MENU; ni_draw_tabs(); ni_draw_tile(ni_mcur); }
}

/* =====================================================================
 *  VIEW CHANGES
 * ===================================================================== */
// the content area (between header and hint line) was cleared
FLASHMEM static void ni_invalidate_content()
{
  memset(ni_rc, 0, sizeof(ni_rc));
  memset(&ni_hd, 0, sizeof(ni_hd));
  memset(&ni_sbar, 0, sizeof(ni_sbar));
  for (uint8_t j = 0; j < NI_MAX_PER_PAGE; j++) ni_cells[j].used = false;
  ni_gsb_drawn = -1;
  ni_grid_msg = false;
}

// the screen was cleared: nothing of the caches is on screen any more
FLASHMEM static void ni_invalidate_all()
{
  ni_invalidate_content();
  ni_sb_drawn = -1;
}

// draw the content of the current view (caches decide what is needed)
FLASHMEM static void ni_draw_view()
{
  switch (ni_view) {
  case NV_TRACKS: case NV_SEQ: ni_keep_visible(); ni_draw_list(); break;
  case NV_TRACK: ni_draw_track_page(); break;
  default: ni_draw_menu(); break;
  }
}

FLASHMEM static void ni_redraw_all()
{
  if (!ni_open) return;
  checkWebRemote();
  display.fillScreen(NI_BG);
  ni_invalidate_all();
  ni_draw_header();
  ni_draw_view();
  if (ni_pk) ni_pk_draw();
  ni_draw_hint(true);
  ni_full = false;
}

// redraw what changed in the current view (caches decide)
FLASHMEM static void ni_update_view()
{
  switch (ni_view) {
  case NV_TRACKS: case NV_SEQ: ni_draw_list(); break;
  case NV_TRACK: ni_draw_tp_head(); ni_draw_subbar(); ni_draw_grid(); break;
  default: ni_draw_tile(ni_mcur); break;
  }
}

FLASHMEM static void ni_set_view(uint8_t v)
{
  ni_view = v;
  global_edit_state = false;
  ni_tabs = false;
  if (v == NV_TRACK) {
    ni_tbar = false;
    ni_tcur = 0;
    ni_build(ni_track);
    if (ni_np == 0) { ni_tbar = true; ni_tbarcur = ni_tsub == 0 ? 3 : 2; }
  }
  else unregisterScope();
  ni_redraw_all();
}

FLASHMEM static void ni_open_track(uint8_t t, uint8_t sub)
{
  ni_track = t;
  ni_tsub = sub;
  ni_set_view(NV_TRACK);
}

FLASHMEM static void ni_tab_activate(uint8_t tab)
{
  ni_tabs = false;
  switch (tab) {
  case NT_TRACKS: ni_set_view(NV_TRACKS); break;
  case NT_SEQ:    ni_set_view(NV_SEQ); break;
  case NT_MIXER:  ni_jump(UI_func_mixer); break;
  case NT_MASTER: ni_jump(UI_func_master_effects); break;
  case NT_SONG:   ni_open_seq(USEQ_TAB_SONG); break;
  default:        ni_set_view(NV_MENU); break;
  }
}

FLASHMEM static void ni_focus_tabs()
{
  ni_tabs = true;
  global_edit_state = false;
  ni_tabcur = ni_view_tab();
  ni_draw_tabs();
  ni_update_view();
}

FLASHMEM static void ni_unfocus_tabs()
{
  ni_tabs = false;
  ni_draw_tabs();
  ni_update_view();
}

/* --- track page cursor ---------------------------------------------- */
FLASHMEM static void ni_tp_set_cursor(int16_t c)
{
  if (ni_np == 0) return;
  if (c < 0) c = 0;
  if (c >= ni_np) c = ni_np - 1;
  ni_tcur = (uint8_t)c;
  ni_draw_subbar();          // page number
  ni_draw_grid();            // a new page reuses the cells: only the differences are drawn
}

FLASHMEM static void ni_tp_to_bar(uint8_t item)
{
  ni_tbar = true;
  global_edit_state = false;
  ni_tbarcur = item;
  ni_draw_subbar();
  ni_draw_grid();
}

FLASHMEM static void ni_tp_to_grid()
{
  if (ni_np == 0) return;
  ni_tbar = false;
  ni_draw_subbar();
  ni_draw_grid();
}

FLASHMEM static void ni_tp_set_sub(uint8_t s)
{
  if (s == ni_tsub) return;
  ni_tsub = s;
  ni_tcur = 0;
  global_edit_state = false;
  ni_build(ni_track);
  ni_tbarcur = s;
  ni_draw_track_page();
}

// the FAV button: mark / unmark the voice; the knob that was selected keeps the focus
// (from the bar, reached with the encoder / D-pad, the focus goes back to it)
FLASHMEM static void ni_fav_button()
{
  const int8_t dx = ni_trk_dx(ni_track);
  if (dx < 0) return;
  const NiParam p = { NP_PRESET, PR_DX_FAV, (uint8_t)dx };
  ni_pr_set(p, ni_is_fav((uint8_t)dx) ? 0 : 1);
  if (ni_np) ni_tbar = false;
  ni_draw_subbar();
  ni_draw_grid();
}

FLASHMEM static void ni_tp_bar_press()
{
  switch (ni_tbarcur) {
  case 0: ni_tp_set_sub(0); break;
  case 1: ni_tp_set_sub(1); break;
  case 2: if (ni_tsub == 0) ni_pk_open(); else ni_open_pattern(ni_track); break;
  case 3: if (ni_tsub == 0) ni_open_editor(ni_track); else ni_open_setup(ni_track); break;
  default:                                           // FAV: mark / unmark the voice
    ni_fav_button();
    break;
  }
}

// a value of the track page changed by d steps
/* the right LED ring (MAM boards, LED_RINGS) shows the parameter being changed:
 * while it is in edit mode, and for a moment after a direct change (ENC L,
 * touch drag), see ni_led_ring_value()                                     */
#define NI_LED_HOLD_MS 1500
static uint32_t ni_led_until = 0;
FLASHMEM static void ni_led_touch() { ni_led_until = millis() + NI_LED_HOLD_MS; }

FLASHMEM static void ni_tp_change(int16_t d, uint16_t speed)
{
  if (ni_np == 0 || ni_tbar) return;
  ni_led_touch();
  const NiParam p = ni_p[ni_tcur];
  const int16_t v = np_get(p, ni_track);
  if (!np_set(p, ni_track, v + d * np_step(p, speed))) return;
  // knobs that change the list: the drum / key selector, ARP on / off, DEVICE
  if (p.kind == NP_PRESET || (p.kind == NP_INS && p.a == IF_DX_POOL))
    ni_draw_tp_head();                            // the voice / preset name
  if (p.kind == NP_SUB || (p.kind == NP_TRK && (p.a == TF_ARP || p.a == TF_DEVICE))) {
    ni_build(ni_track);
    for (uint8_t i = 0; i < ni_np; i++) if (ni_p[i].kind == p.kind && ni_p[i].a == p.a) ni_tcur = i;
    if (p.kind == NP_TRK && p.a == TF_DEVICE) ni_draw_tp_head();
    ni_draw_subbar();
  }
  ni_draw_grid();
}

// push (or a tap) on the selected knob: an on / off knob toggles, others enter / leave edit mode
FLASHMEM static void ni_tp_push()
{
  if (ni_np == 0) return;
  const NiParam& p = ni_p[ni_tcur];
  if (!global_edit_state && np_lo(p) == 0 && np_hi(p) == 1) {
    ni_tp_change(np_get(p, ni_track) ? -1 : 1, 1);
    ni_draw_subbar();
    return;
  }
  global_edit_state = !global_edit_state;
  ni_draw_grid();
}

/* --- SEQ view value change ------------------------------------------ */
FLASHMEM static void ni_seq_change(int16_t d, uint16_t speed)
{
  if (ni_scol == 0) return;
  const uint8_t f = NI_STRIP[ni_scol - 1];
  if (!ni_strip_ok(ni_track, f)) return;
  const NiParam p = { NP_TRK, f, 0 };
  ni_led_touch();
  if (!np_set(p, ni_track, np_get(p, ni_track) + d * np_step(p, speed))) return;
  ni_draw_list();
}

/* =====================================================================
 *  INPUT
 * ===================================================================== */
#if defined(MDT_CIRCLE)
// coarse steps for left / right while editing on the host builds (RG353V ...): 10 steps
// for ranges of 50 values and more, about a fifth of smaller ranges (at least 1)
FLASHMEM static int16_t np_coarse(const NiParam& p)
{
  const int16_t range = np_hi(p) - np_lo(p);
  if (range >= 50) return 10;
  return range >= 10 ? range / 5 : 1;
}
#endif

// steps of a left / right press while a value is edited: on the host builds
// (D-pad left / right = ENC L) coarse, faster than up / down; a real ENC L
// (Teensy) turns in single steps as before
FLASHMEM static int16_t ni_lr_steps()
{
#if defined(MDT_CIRCLE)
  if (ni_view == NV_SEQ && ni_scol > 0) {
    const NiParam p = { NP_TRK, NI_STRIP[ni_scol - 1], 0 };
    return np_coarse(p);
  }
  if (ni_view == NV_TRACK && ni_np) return np_coarse(ni_p[ni_tcur]);
#endif
  return 1;
}
/* TRACKS / SEQ list navigation
 *  acceleration: ENC R turned fast in one direction moves a whole track
 *  per detent (same column) instead of element by element. A slow turn
 *  steps through every element as before. NI_LIST_ACCEL 0 turns it off.  */
#ifndef NI_LIST_ACCEL
#define NI_LIST_ACCEL 1
#endif
#define NI_ACC_GAP_MS   70     // detents closer than this count as a fast turn
#define NI_ACC_DETENTS  3      // fast detents in a row before whole tracks are stepped

static uint32_t ni_acc_ms = 0;
static int8_t   ni_acc_dir = 0;
static uint8_t  ni_acc_cnt = 0;

// true while ENC R is turned fast (call once per detent)
FLASHMEM static bool ni_list_fast(int8_t dir)
{
#if NI_LIST_ACCEL
  const uint32_t now = millis();
  if (dir == ni_acc_dir && now - ni_acc_ms < NI_ACC_GAP_MS) {
    if (ni_acc_cnt < 255) ni_acc_cnt++;
  }
  else ni_acc_cnt = 0;
  ni_acc_dir = dir;
  ni_acc_ms = now;
  return ni_acc_cnt >= NI_ACC_DETENTS;
#else
  (void)dir;
  return false;
#endif
}

FLASHMEM static void ni_list_move(int8_t dRow, int8_t dCol, int8_t linear)
{
  const uint8_t cols = ni_view == NV_TRACKS ? 3 : 7;
  uint8_t& col = ni_view == NV_TRACKS ? ni_col : ni_scol;
  const uint8_t oldT = ni_track;
  int16_t t = ni_track, c = col;
  if (linear && ni_list_fast(linear > 0 ? 1 : -1)) {   // fast turn: whole tracks
    dRow = linear > 0 ? 1 : -1;
    dCol = 0;
    linear = 0;
    t = constrain((int16_t)(t + dRow), (int16_t)0, (int16_t)(USEQ_NUM_TRACKS - 1));
  }
  else if (linear) {
    const int16_t total = USEQ_NUM_TRACKS * cols;
    int16_t idx = t * cols + c + linear;
    if (idx < 0) { ni_focus_tabs(); return; }
    if (idx >= total) idx = total - 1;
    t = idx / cols; c = idx % cols;
  }
  else {
    t += dRow; c += dCol;
    if (t < 0) { ni_focus_tabs(); return; }
    if (t >= USEQ_NUM_TRACKS) t = USEQ_NUM_TRACKS - 1;
    if (c < 0) c = 0;
    if (c >= cols) c = cols - 1;
  }
  if (t == ni_track && c == col) return;
  global_edit_state = false;
  ni_track = (uint8_t)t;
  col = (uint8_t)c;
  ni_list_sel_changed(oldT);
}

FLASHMEM static void ni_list_press()
{
  if (ni_view == NV_TRACKS) {
    if (ni_col == 0) { ni_toggle_mute(ni_track); ni_update_view(); return; }
    ni_open_track(ni_track, ni_col == 1 ? 0 : 1);
    return;
  }
  // SEQ view
  if (ni_scol == 0) { ni_open_track(ni_track, 1); return; }
  global_edit_state = !global_edit_state;
  ni_draw_list();
}

FLASHMEM static void ni_back()
{
  if (ni_pk) { ni_pk_close(); return; }
  if (global_edit_state) {
    global_edit_state = false;
    ni_update_view();
    return;
  }
  if (ni_tabs) {
    if (ni_view != NV_TRACKS) ni_set_view(NV_TRACKS);
    else ni_unfocus_tabs();
    return;
  }
  if (ni_view == NV_TRACK) { ni_set_view(NV_TRACKS); return; }
  ni_focus_tabs();
}

FLASHMEM static void ni_input(const EncoderEvents& r, const EncoderEvents& l)
{
  uint8_t pd = r.turned ? ni_take_dir() : (uint8_t)NI_DIR_NONE;
  const int8_t rd = r.turned ? (int8_t)r.dir : 0;           // +1 = next / more
  int8_t ld = l.turned ? (int8_t)l.dir : 0;
#if defined(MDT_CIRCLE)
  // host builds (RG353V, Vita, Steam Deck ...: hostwindow.cpp) send the D-pad as encoder
  // turns, without the direction hook: up / down = ENC R, left / right = ENC L. Outside
  // edit mode they move the cursor (2D) and never change a value; in edit mode both pairs
  // change it (ui_dpad_edit_mode() reads global_edit_state: edit mapping, up = more).
  if (!global_edit_state && pd == NI_DIR_NONE) {
    if (rd) pd = rd < 0 ? NI_DIR_UP : NI_DIR_DOWN;
    else if (ld) pd = ld > 0 ? NI_DIR_RIGHT : NI_DIR_LEFT;
    ld = 0;
  }
#endif
  // gamepad: up / right = more, down / left = less (for values)
  const int8_t pv = (pd == NI_DIR_UP || pd == NI_DIR_RIGHT) ? 1 : ((pd == NI_DIR_DOWN || pd == NI_DIR_LEFT) ? -1 : 0);

  if (l.pressed) { ni_back(); return; }

  // ---- instrument picker
  if (ni_pk) {
    if (r.pressed) { ni_pk_assign(); return; }
    if (pd == NI_DIR_LEFT) ni_pk_cat(-1);
    else if (pd == NI_DIR_RIGHT) ni_pk_cat(1);
    else if (pd == NI_DIR_UP) ni_pk_move(-1);
    else if (pd == NI_DIR_DOWN) ni_pk_move(1);
    else if (rd) ni_pk_move(rd);
    if (ld) ni_pk_cat(ld);
    return;
  }

  // ---- header tabs
  if (ni_tabs) {
    if (r.pressed) { ni_tab_activate(ni_tabcur); return; }
    int8_t d = 0;
    if (pd == NI_DIR_LEFT) d = -1;
    else if (pd == NI_DIR_RIGHT) d = 1;
    else if (pd == NI_DIR_DOWN) { ni_unfocus_tabs(); return; }
    else if (pd == NI_DIR_NONE) d = rd ? rd : ld;
    const int8_t c = (int8_t)ni_tabcur + d;
    if (d && c >= 0 && c < NT_COUNT) { ni_tabcur = (uint8_t)c; ni_draw_tabs(); }
    return;
  }

  if (r.longPressed) {
    if (ni_view != NV_MENU) {
      ni_toggle_mute(ni_track);
      ni_update_view();
    }
    return;
  }

  switch (ni_view) {
  case NV_TRACKS:
  case NV_SEQ:
    if (r.pressed) { ni_list_press(); return; }
    if (global_edit_state && ni_view == NV_SEQ) {
      if (pd) ni_seq_change(pv, 1);
      else if (rd) ni_seq_change(rd, r.speed);
      if (ld) ni_seq_change(ld * ni_lr_steps(), l.speed);
      return;
    }
    if (pd == NI_DIR_UP) ni_list_move(-1, 0, 0);
    else if (pd == NI_DIR_DOWN) ni_list_move(1, 0, 0);
    else if (pd == NI_DIR_LEFT) ni_list_move(0, -1, 0);
    else if (pd == NI_DIR_RIGHT) ni_list_move(0, 1, 0);
    else if (rd) ni_list_move(0, 0, rd);
    if (ld) {
      if (ni_view == NV_SEQ) ni_seq_change(ld, l.speed);
      else ni_jump(UI_func_volume);                        // as everywhere: ENC L = volume
    }
    return;

  case NV_TRACK:
    if (ni_tbar) {
      if (r.pressed) { ni_tp_bar_press(); return; }
      int8_t d = 0;
      if (pd == NI_DIR_LEFT) d = -1;
      else if (pd == NI_DIR_RIGHT) d = 1;
      else if (pd == NI_DIR_UP) { ni_focus_tabs(); return; }
      else if (pd == NI_DIR_DOWN) { ni_tp_to_grid(); return; }
      else d = rd;
      if (d) {
        const int8_t c = (int8_t)ni_tbarcur + d;
        if (c < 0) return;
        if (c >= ni_sub_count()) { ni_tp_to_grid(); return; }
        ni_tbarcur = (uint8_t)c;
        ni_draw_subbar();
      }
      if (ld) ni_tp_set_sub(ld > 0 ? 1 : 0);
      return;
    }
    if (r.pressed) {
      if (ni_np) ni_tp_push();
      return;
    }
    if (global_edit_state) {
      if (pd) ni_tp_change(pv, 1);
      else if (rd) ni_tp_change(rd, r.speed);
      if (ld) ni_tp_change(ld * ni_lr_steps(), l.speed);
      return;
    }
    if (pd == NI_DIR_LEFT) ni_tp_set_cursor((int16_t)ni_tcur - 1);
    else if (pd == NI_DIR_RIGHT) ni_tp_set_cursor((int16_t)ni_tcur + 1);
    else if (pd == NI_DIR_UP) {
      if ((ni_tcur % ni_per_page()) < ni_gl().cols) ni_tp_to_bar(ni_tsub);
      else ni_tp_set_cursor((int16_t)ni_tcur - ni_gl().cols);
    }
    else if (pd == NI_DIR_DOWN) ni_tp_set_cursor((int16_t)ni_tcur + ni_gl().cols);
    else if (rd) {
      if (rd < 0 && ni_tcur == 0) ni_tp_to_bar(3);
      else ni_tp_set_cursor((int16_t)ni_tcur + rd);
    }
    if (ld) ni_tp_change(ld, l.speed);
    return;

  default:   // MENU
    if (r.pressed) { ni_jump(NI_TILES[ni_mcur].fn); return; }
    if (pd == NI_DIR_LEFT) ni_menu_move(-1);
    else if (pd == NI_DIR_RIGHT) ni_menu_move(1);
    else if (pd == NI_DIR_UP) ni_menu_vert(-1);
    else if (pd == NI_DIR_DOWN) ni_menu_vert(1);
    else if (rd) {
      if (rd < 0 && ni_mcur == 0) ni_focus_tabs();
      else ni_menu_move(rd);
    }
    if (ld) ni_menu_move((int8_t)(ld * 4));
    return;
  }
}

/* =====================================================================
 *  TOUCH
 * ===================================================================== */
static bool     ni_twas = false, ni_tdrag = false;
static int16_t  ni_tx0, ni_ty0, ni_tlast;
static uint8_t  ni_tzone = 0;      // 0 none, 1 knob drag, 2 list scroll

FLASHMEM static void ni_touch_press(int16_t x, int16_t y)
{
  ni_tzone = 0;
  if (ni_pk || y < NI_HDR_H) return;
  // a knob under the finger gets selected at once, so a drag edits it
  if (ni_view == NV_TRACK && !ni_tbar && y >= NI_GRID_Y && ni_np) {
    for (uint8_t j = 0; j < ni_per_page(); j++) {
      const uint8_t i = ni_page() * ni_per_page() + j;
      if (i < ni_np && ni_cell_hit(j, x, y)) {
        if (i != ni_tcur) { global_edit_state = false; ni_tp_set_cursor(i); }
        ni_tzone = 1;
        return;
      }
    }
  }
  if (ni_view == NV_SEQ && y >= NI_CONT_Y && y < NI_CONT_Y + NI_ROWS * NI_ROW_H && x >= NI_STRIP_X && x < NI_STRIP_X + 6 * NI_STRIP_W) {
    const uint8_t t = ni_scroll + (uint8_t)((y - NI_CONT_Y) / NI_ROW_H);
    const uint8_t c = (uint8_t)((x - NI_STRIP_X) / NI_STRIP_W) + 1;
    if (t == ni_track && c == ni_scol) { ni_tzone = 1; return; }
  }
  if ((ni_view == NV_TRACKS || ni_view == NV_SEQ) && y >= NI_CONT_Y && y < NI_HINT_Y) ni_tzone = 2;
}

FLASHMEM static void ni_touch_tap(int16_t x, int16_t y)
{
  // header
  if (y < NI_HDR_H) {
    if (ni_pk) return;
    if (x >= 248 && x < 300) { toggle_sequencer_play_status(); return; }
    for (uint8_t i = 0; i < NT_COUNT; i++) {
      const int16_t tx = ni_tab_x(i), w = (int16_t)strlen(NI_TABN[i]) * 6 + 8;
      if (x >= tx && x < tx + w) { ni_tab_activate(i); return; }
    }
    return;
  }
  if (y >= NI_HINT_Y) return;
  // picker
  if (ni_pk) {
    if (x < NI_PK_X || x >= NI_PK_X + NI_PK_W || y < NI_PK_Y || y >= NI_PK_Y + NI_PK_H) { ni_pk_close(); return; }
    if (y >= NI_PK_Y + 18 && y < NI_PK_Y + 32) {
      const int16_t c = (x - NI_PK_X - 6) / ((NI_PK_W - 12) / 5);
      if (c >= 0 && c < 5) ni_pk_cat((int8_t)(c - ni_pkcat));
      return;
    }
    if (y >= NI_PK_Y + 36) {
      const uint8_t i = ni_pkscroll + (uint8_t)((y - NI_PK_Y - 36) / NI_PK_ROWH);
      if (i >= ni_pkn) return;
      if (i == ni_pkcur) ni_pk_assign();
      else ni_pk_move((int8_t)(i - ni_pkcur));
    }
    return;
  }
  ni_tabs = false;
  switch (ni_view) {
  case NV_TRACKS:
  case NV_SEQ: {
    const uint8_t t = ni_scroll + (uint8_t)((y - NI_CONT_Y) / NI_ROW_H);
    if (t >= USEQ_NUM_TRACKS) return;
    uint8_t c;
    if (ni_view == NV_TRACKS) c = x < NI_IN_X ? 0 : (x < NI_SQ_X ? 1 : 2);
    else c = x < NI_STRIP_X ? 0 : (uint8_t)min(6, (x - NI_STRIP_X) / NI_STRIP_W + 1);
    uint8_t& col = ni_view == NV_TRACKS ? ni_col : ni_scol;
    if (t == ni_track && c == col) { ni_list_press(); return; }
    const uint8_t old = ni_track;
    global_edit_state = false;
    ni_track = t;
    col = c;
    ni_draw_tabs();
    ni_list_sel_changed(old);
    return;
  }
  case NV_TRACK:
    if (y >= 78 && y < 92) {
      if (x >= NI_W - 40) { ni_toggle_grid(); return; }   // the page number: 2 x 6 <-> 3 x 7
      for (uint8_t i = 0; i < ni_sub_count(); i++) {
        const int16_t sx = ni_sub_x(i), w = (int16_t)strlen(ni_sub_name(i)) * 6 + 10;
        if (x >= sx && x < sx + w) {
          if (i == 4) { ni_fav_button(); return; }   // FAV: the selected knob keeps the focus
          ni_tbar = true; ni_tbarcur = i; ni_draw_subbar(); ni_tp_bar_press(); return;
        }
      }
      return;
    }
    if (y < 78) {                                         // name card: instrument picker
      if (x < 160) ni_pk_open();
      return;
    }
    if (ni_tbar && ni_np) ni_tp_to_grid();
    for (uint8_t j = 0; j < ni_per_page(); j++) {
      const uint8_t i = ni_page() * ni_per_page() + j;
      if (i < ni_np && ni_cell_hit(j, x, y)) {
        if (i == ni_tcur) ni_tp_push();
        else ni_tp_set_cursor(i);
        return;
      }
    }
    return;
  default:
    for (uint8_t i = 0; i < NI_NTILES; i++) {
      int16_t vy; uint8_t col, row;
      ni_tile_pos(i, vy, col, row);
      const int16_t ty = NI_CONT_Y + vy - ni_mscroll, tx = 3 + col * (NI_TILE_W + 2);
      if (x >= tx && x < tx + NI_TILE_W && y >= ty && y < ty + NI_TILE_H) {
        if (i == ni_mcur) ni_jump(NI_TILES[i].fn);
        else ni_menu_move((int8_t)(i - ni_mcur));
        return;
      }
    }
    return;
  }
}

FLASHMEM static void ni_touch_drag(int16_t x, int16_t y)
{
  (void)x;
  const int16_t dy = ni_tlast - y;
  if (ni_tzone == 1) {
    if (abs(dy) < 4) return;
    const int16_t steps = dy / 4;
    ni_tlast -= steps * 4;
    if (ni_view == NV_TRACK) ni_tp_change(steps, 1);
    else ni_seq_change(steps, 1);
    return;
  }
  if (ni_tzone == 2) {
    if (abs(dy) < NI_ROW_H / 2) return;
    const int8_t d = dy > 0 ? 1 : -1;
    ni_tlast -= d * (NI_ROW_H / 2);
    const int16_t s = (int16_t)ni_scroll + d;
    if (s < 0 || s > USEQ_NUM_TRACKS - NI_ROWS) return;
    ni_scroll = (uint8_t)s;
    if (ni_track < ni_scroll) ni_track = ni_scroll;
    if (ni_track >= ni_scroll + NI_ROWS) ni_track = ni_scroll + NI_ROWS - 1;
    ni_draw_list();
  }
}

FLASHMEM static void ni_touch_handler()
{
  if (!ni_open) return;
  const bool down = numTouchPoints > 0;
  const int16_t x = ts.p.x, y = ts.p.y;
  if (down && !ni_twas) {
    ni_tx0 = x; ni_ty0 = y; ni_tlast = y;
    ni_tdrag = false;
    ni_touch_press(x, y);
  }
  else if (down) {
    if (!ni_tdrag && (abs(y - ni_ty0) > 8 || abs(x - ni_tx0) > 8)) ni_tdrag = true;
    if (ni_tdrag) ni_touch_drag(x, y);
  }
  else if (ni_twas) {
    if (!ni_tdrag) ni_touch_tap(ni_tx0, ni_ty0);
    ni_tzone = 0;
  }
  ni_twas = down;
}

/* =====================================================================
 *  OLEDS (MAM boards: OLED_DISPLAYS, one small OLED above each encoder)
 *  Like the classic pages (e.g. UI_func_voice_select with helptext_l() /
 *  helptext_r()): the left OLED shows what a push of the left encoder does
 *  (its second line, START / STOP SEQ., is drawn by helptext_oled()), the
 *  right OLED what is selected and what the right encoder does with it, for
 *  a parameter its name and value. Only the OLEDs are written (helptext_oled_*):
 *  the new UI has its own hint line on the screen.
 *  Size 2 text: two lines of 10 characters on each OLED.
 * ===================================================================== */
#ifdef OLED_DISPLAYS
extern bool oled_ring_screensaver_active;
extern char last_right_helptext[21];      // touch.cpp: what the right OLED shows
#if defined MINI_ENCODER
extern bool I2C_encoderActivity;
extern bool tapTempoActive;
#endif
#define NI_OLED_MIN_MS 60      // the right OLED at most every 60 ms (a value turned fast)

// two lines of 10 characters: line 1 padded, so line 2 starts on the second row
FLASHMEM static void ni_oled_lines(char* out, const char* l1, const char* l2)
{
  uint8_t n = 0;
  for (; l1[n] && n < 10; n++) out[n] = l1[n];
  while (n < 10) out[n++] = ' ';
  uint8_t i = 0;
  for (; l2[i] && i < 10; i++) out[n++] = l2[i];
  out[n] = 0;
}

// a name of up to 20 characters on two lines, split at a space if it is longer than 10
FLASHMEM static void ni_oled_name(char* out, const char* name)
{
  char a[11], b[11];
  const uint8_t len = (uint8_t)strlen(name);
  if (len <= 10) { ni_oled_lines(out, name, ""); return; }
  int8_t cut = 10;                                  // after a space or a '+' ("DELAY+" "REVERB")
  while (cut > 0 && name[cut] != ' ' && name[cut - 1] != '+') cut--;
  if (cut <= 0) cut = 10;
  strlcpy(a, name, (size_t)cut + 1);
  strlcpy(b, name + cut + (name[cut] == ' ' ? 1 : 0), sizeof b);
  ni_oled_lines(out, a, b);
}

FLASHMEM static void ni_oled_param(char* out, const NiParam& p, uint8_t t)
{
  char lab[12], val[12], v2[12];
  np_label(p, lab);
  np_fmt(p, np_get(p, t), val);
  if (global_edit_state) { snprintf(v2, sizeof v2, PSTR("> %.8s"), val); ni_oled_lines(out, lab, v2); }
  else ni_oled_lines(out, lab, val);
}

FLASHMEM static void ni_oled_update()
{
  if (oled_ring_screensaver_active) return;
#if defined MINI_ENCODER
  if (I2C_encoderActivity || tapTempoActive) return;   // they own the right OLED for a moment
#endif
  // ---- left: what a push of the left encoder (BACK) does
  const char* left;
  if (ni_pk) left = PSTR("CANCEL");
  else if (global_edit_state) left = PSTR("DONE");
  else if (ni_tabs) left = ni_view != NV_TRACKS ? PSTR("TRACKS") : back_text;
  else if (ni_view == NV_TRACK) left = PSTR("TRACKS");
  else left = PSTR("TABS");
  helptext_oled_l(left);

  // ---- right: the selection and what it does
  char out[21], a[12], b[12];
  if (ni_pk) ni_oled_lines(out, PSTR("INSTRUMENT"), NI_PKCAT[ni_pkcat]);
  else if (ni_tabs) {
    snprintf(a, sizeof a, PSTR("TAB %s"), NI_TABN[ni_tabcur]);
    ni_oled_lines(out, a, PSTR("PUSH:OPEN"));
  }
  else {
    switch (ni_view) {
    case NV_TRACKS:
    case NV_SEQ: {
      ni_trk_label(ni_track, b);
      snprintf(a, sizeof a, PSTR("TRACK %.4s"), b);   // the OLED shows 10 characters
      if (ni_view == NV_SEQ && ni_scol > 0 && ni_strip_ok(ni_track, NI_STRIP[ni_scol - 1])) {
        const NiParam p = { NP_TRK, NI_STRIP[ni_scol - 1], 0 };
        ni_oled_param(out, p, ni_track);
      }
      else if (ni_view == NV_TRACKS && ni_col == 0) ni_oled_lines(out, a, PSTR("PUSH:MUTE"));
      else if (ni_view == NV_TRACKS && ni_col == 1) ni_oled_lines(out, a, PSTR("OPEN SOUND"));
      else ni_oled_lines(out, a, PSTR("OPEN SEQ."));
      break;
    }
    case NV_TRACK:
      if (ni_tbar) {
        ni_trk_label(ni_track, b);
        snprintf(a, sizeof a, PSTR("TRACK %.4s"), b);   // the OLED shows 10 characters
        if (ni_tbarcur == 4) ni_oled_lines(out, a, ni_is_fav((uint8_t)ni_trk_dx(ni_track)) ? PSTR("FAV: YES") : PSTR("FAV: NO"));
        else ni_oled_lines(out, a, ni_sub_name(ni_tbarcur));
      }
      else if (ni_np) ni_oled_param(out, ni_p[ni_tcur], ni_track);
      else ni_oled_lines(out, PSTR("NO PARAM."), PSTR("OPEN EDIT."));
      break;
    default:
      ni_oled_name(out, NI_TILES[ni_mcur].name);
      break;
    }
  }
  if (strcmp(out, last_right_helptext) == 0) return;
  static uint32_t lastMs = 0;
  if (millis() - lastMs < NI_OLED_MIN_MS) return;     // the next frame sends it
  lastMs = millis();
  helptext_oled_r(out);
}
#endif

/* =====================================================================
 *  PERIODIC UPDATE
 * ===================================================================== */
FLASHMEM static void ni_periodic()
{
  if (!ni_open) return;
  if (ni_full) { ni_redraw_all(); return; }
  ni_draw_status();
  ni_meters_tick();
#ifdef OLED_DISPLAYS
  ni_oled_update();
#endif
  if (!ni_pk) {
    switch (ni_view) {
    case NV_TRACKS: case NV_SEQ: ni_draw_list(); break;
    case NV_TRACK:
      ni_draw_tp_head();       // mute, voice name ... (only changes are drawn)
      ni_draw_subbar();        // FAV state
      ni_draw_tp_pattern();
      ni_draw_grid();          // values changed by MIDI CC ...
      break;
    default: break;
    }
  }
  ni_draw_hint(false);
}

/* =====================================================================
 *  HOOKS (declared in UI.h, called from UI.cpp / MicroDexed-touch.ino)
 * ===================================================================== */
FLASHMEM bool ni_enabled() { return configuration.sys.new_interface; }

/* For the right LED ring (UI.cpp update_right_led_ring()): what the new UI is
 * changing. 0 = the new UI is not shown (the ring works as on the other pages),
 * 1 = it is shown, but nothing is being changed (ring off),
 * 2 = value / minVal / maxVal of the selected parameter.
 * A parameter is shown while it is in edit mode and for NI_LED_HOLD_MS after a
 * change without edit mode (ENC L, touch drag).                              */
FLASHMEM uint8_t ni_led_ring_value(int16_t& value, int16_t& minVal, int16_t& maxVal)
{
  if (!configuration.sys.new_interface || !ni_open) return 0;
  const bool active = global_edit_state || (int32_t)(millis() - ni_led_until) < 0;
  if (!active || ni_pk || ni_tabs) return 1;
  NiParam p;
  if (ni_view == NV_TRACK && !ni_tbar && ni_np) p = ni_p[ni_tcur];
  else if (ni_view == NV_SEQ && ni_scol > 0 && ni_strip_ok(ni_track, NI_STRIP[ni_scol - 1]))
    p = { NP_TRK, NI_STRIP[ni_scol - 1], 0 };
  else return 1;
  value = np_get(p, ni_track);
  minVal = np_lo(p);
  maxVal = np_hi(p);
  // BANK / VOICE reach one step past their range (the direction counts): the real range
  if (p.kind == NP_PRESET && (p.a == PR_DX_BANK || p.a == PR_DX_VOICE)) { minVal = 0; maxVal--; }
  return maxVal > minVal ? 2 : 1;
}

/* For MIDI CC auto-learn (midi_cc_mapping.h scc_page_selection()): the SCC
 * parameter of the selected knob of a track's SOUND page. Only an
 * instrument parameter of SCC_PARAMS can be mapped (not the sequencer
 * settings, presets, the drum sample / key selector or the MIDI channel). */
FLASHMEM bool ni_scc_selection(uint8_t& idx, uint8_t& sub)
{
  if (!ni_open || ni_pk || ni_tabs || ni_view != NV_TRACK || ni_tbar || ni_tsub != 0) return false;
  if (ni_np == 0 || ni_tcur >= ni_np) return false;
  const NiParam& p = ni_p[ni_tcur];
  if (p.kind != NP_SCC || p.a >= SCC_NUM) return false;
  idx = p.a;
  sub = p.b;
  return true;
}

FLASHMEM void ni_scc_msg(const char* m) { ni_msg(m); }

FLASHMEM bool ni_page_active()
{
  return configuration.sys.new_interface
    && LCDML.FUNC_getID() == LCDML.OTHER_getIDFromFunction(UI_func_ni_main);
}

// the text menu would be drawn: open the new interface instead
FLASHMEM bool ni_menu_redirect()
{
  if (!configuration.sys.new_interface) return false;
  if (ni_ready) LCDML.OTHER_jumpToFunc(UI_func_ni_main);
  return true;              // during boot: draw nothing, setup() jumps itself
}

FLASHMEM bool ni_boot_jump()
{
  if (!configuration.sys.new_interface) return false;
  LCDML.OTHER_jumpToFunc(UI_func_ni_main);
  return true;
}

FLASHMEM void ni_boot_done() { ni_ready = true; }

FLASHMEM void ni_pad(uint8_t dir)
{
  ni_pad_dir = dir;
  ni_pad_ms = millis();
}


/* =====================================================================
 *  THE PAGE
 * ===================================================================== */
FLASHMEM void UI_func_ni_main(uint8_t param)
{
  (void)param;
  if (LCDML.FUNC_setup()) {
    ni_open = true;
    ni_pk = false;
    global_edit_state = false;
    ni_pad_dir = NI_DIR_NONE;
    encoderDir[ENC_R].reset();
    encoderDir[ENC_L].reset();
    if (ni_view == NV_TRACK) ni_build(ni_track);
    if (ni_track >= USEQ_NUM_TRACKS) ni_track = 0;
    ni_br_checked = -1;                  // presets may have been saved meanwhile
    ni_favc.ok = false;                  // favourites may have changed on the voice page
    ni_twas = numTouchPoints > 0;
    ni_tzone = 0;
    registerTouchHandler(ni_touch_handler);
    ni_full = true;
    ni_redraw_all();
    LCDML.FUNC_setLoopInterval(30);
  }

  if (LCDML.FUNC_loop()) {
    const EncoderEvents r = getEncoderEvents(ENC_R);
    const EncoderEvents l = getEncoderEvents(ENC_L);
    if (r.turned || r.pressed || r.longPressed || l.turned || l.pressed)
      ni_input(r, l);
    ni_periodic();
  }

  if (LCDML.FUNC_close()) {
    ni_open = false;
    global_edit_state = false;          // the next page starts without an edit state
    unregisterTouchHandler();
    unregisterScope();
    encoderDir[ENC_R].reset();
    encoderDir[ENC_L].reset();
    display.setTextSize(2);
    display.fillScreen(COLOR_BACKGROUND);
  }
}

#endif // NEW_INTERFACE
