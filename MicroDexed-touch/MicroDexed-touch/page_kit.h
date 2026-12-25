// ============================================================================
//  Page kit (included by UI.cpp): the look that the file manager, the MIDI
//  player, the recorder, the performance and the MIDI send pages share
//
//  Only fillRect() and print() are used (and TouchButton for the buttons):
//  these are what the web remote and the ESP32 display mirror.
// ============================================================================

constexpr uint8_t PK_HEAD_H = 27;               // the head of a page with its accent line

FLASHMEM static void pk_fill(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color)
{
  checkWebRemote();
  display.fillRect(x, y, w, h, color);
}

// small text, filled up with spaces to width characters
FLASHMEM static void pk_text(int16_t x, int16_t y, const char* s, uint8_t width, uint16_t color, uint16_t bg)
{
  char b[56];
  if (width > sizeof(b) - 1) width = sizeof(b) - 1;
  snprintf(b, sizeof(b), PSTR("%-*.*s"), (int)width, (int)width, s);
  display.setTextSize(1);
  display.setTextColor(color, bg);
  display.setCursor(x, y);
  display.print(b);
}

// the same in the large font (12 x 16)
FLASHMEM static void pk_text2(int16_t x, int16_t y, const char* s, uint8_t width, uint16_t color, uint16_t bg)
{
  char b[28];
  if (width > sizeof(b) - 1) width = sizeof(b) - 1;
  snprintf(b, sizeof(b), PSTR("%-*.*s"), (int)width, (int)width, s);
  display.setTextSize(2);
  display.setTextColor(color, bg);
  display.setCursor(x, y);
  display.print(b);
  display.setTextSize(1);
}

FLASHMEM static void pk_head_sub(const char* s) { pk_text(4, 15, s, 51, RED, COLOR_BACKGROUND); }

FLASHMEM static void __attribute__((unused)) pk_head_right(const char* s)
{
  char b[20];
  snprintf(b, sizeof(b), PSTR("%18.18s"), s);
  pk_text(DISPLAY_WIDTH - 4 - 18 * CHAR_width_small, 4, b, 18, GREY1, COLOR_BACKGROUND);
}

// an empty page with its head and the back button
FLASHMEM static void pk_page(const char* title, const char* sub)
{
  display.fillScreen(COLOR_BACKGROUND);
  pk_fill(0, PK_HEAD_H - 2, DISPLAY_WIDTH, 2, COLOR_PITCHSMP);
  pk_text(4, 4, title, strlen(title), COLOR_SYSTEXT, COLOR_BACKGROUND);
  pk_head_sub(sub);
  TouchButton::drawButton(GRID.X[0], GRID.Y[5], "GO", back_text, TouchButton::BUTTON_NORMAL);
}

// one line with a coloured tag at its left, 13 pixels high
FLASHMEM static void pk_status(int16_t x, int16_t y, int16_t w, const char* tag, uint16_t tag_color, const char* text, uint16_t color)
{
  pk_fill(x, y, w, 13, GREY4);
  int16_t tx = x + 4;
  if (tag && tag[0]) {
    const int16_t tw = strlen(tag) * CHAR_width_small + 8;
    pk_fill(x, y, tw, 13, tag_color);
    pk_text(x + 4, y + 3, tag, strlen(tag), tag_color == YELLOW || tag_color == GREEN ? COLOR_BACKGROUND : COLOR_SYSTEXT, tag_color);
    tx = x + tw + 6;
  }
  const uint8_t room = (x + w - tx) / CHAR_width_small;
  pk_text(tx, y + 3, text, min((size_t)room, strlen(text)), color, GREY4);
}

FLASHMEM static void pk_scrollbar(int16_t x, int16_t y, uint16_t h, uint16_t count, uint8_t rows, uint16_t skip)
{
  pk_fill(x - 1, y, 5, h, COLOR_BACKGROUND);
  if (count <= rows) return;
  const uint16_t size = max((uint32_t)h * rows / count, (uint32_t)8);
  pk_fill(x + 1, y, 2, h, GREY3);
  pk_fill(x, y + (uint32_t)(h - size) * skip / (count - rows), 4, size, COLOR_PITCHSMP);
}

// the black body of a card with a thin frame
FLASHMEM static void __attribute__((unused)) pk_card(int16_t x, int16_t y, int16_t w, int16_t h)
{
  pk_fill(x, y, w, h, COLOR_BACKGROUND);
  display.drawRect(x, y, w, h, GREY2);
}

// a new tap anywhere but on the back button (that one is handled by loop())
DMAMEM static bool pk_armed;                    // the touch that opened the page has ended

FLASHMEM static bool pk_tap(int16_t& x, int16_t& y)
{
  const bool tap = TouchButton::isAreaPressed(0, 0, DISPLAY_WIDTH, GRID.Y[5] - 1)
    || TouchButton::isAreaPressed(GRID.X[1], GRID.Y[5], DISPLAY_WIDTH - GRID.X[1], TouchButton::BUTTON_SIZE_Y);
  if (numTouchPoints == 0) pk_armed = true;
  if (!tap || !pk_armed) return false;
  x = ts.p.x;
  y = ts.p.y;
  return true;
}

FLASHMEM static bool pk_on_button(int16_t x, int16_t y, uint8_t col, uint8_t row)
{
  return x >= GRID.X[col] && x < GRID.X[col] + (int)TouchButton::BUTTON_SIZE_X
    && y >= GRID.Y[row] && y < GRID.Y[row] + (int)TouchButton::BUTTON_SIZE_Y;
}
