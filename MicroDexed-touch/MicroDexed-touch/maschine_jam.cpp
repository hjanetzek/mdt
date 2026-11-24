/*
   MicroDexed-touch

   The Maschine Jam's driver, see maschine_jam.h: its HID reports, the LEDs
   (blinking, pulsing), the strips and the level meters. What the controls do
   is in jam_control.cpp.

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.
*/

#include "config.h"

#ifdef MASCHINE_JAM

#include <Arduino.h>
#include <Audio.h>
#include <string.h>
#include <stdio.h>
#include "maschine_jam.h"
#include "jam_control.h"

extern AudioAnalyzePeak master_peak_l;
extern AudioAnalyzePeak master_peak_r;

static const unsigned BUTTON_BYTES = 15;
static const unsigned STRIPS = 8;
static const unsigned STRIP_LEDS = 11;
static const int STRIP_MAX = 0x3FF;
static const unsigned PADS = 64;
// RGB LEDs in report 0x81: 0..7 scene buttons, 8..71 pads, 72..79 groups
static const unsigned RGB_LEDS = 80;
static const unsigned RGB_PAD1 = 8, RGB_GROUP1 = 72;

static const uint32_t UPDATE_MS = 10; // at most 100 LED updates/s
static const uint32_t BLINK_MS = 250; // 2 Hz
static const uint32_t STRIPS_MS = 50;

// ---- state ----

static maschine_jam_send_t* jam_send; // nullptr: no Jam

// input
static uint8_t buttons[BUTTON_BYTES];
static int encoder_position; // 4 bit counter, -1: unknown
static int strip_position[STRIPS];
static unsigned events;

// output: what the Jam shows
static uint8_t mono[JAM_MONO_LEDS];
static uint8_t rgb[RGB_LEDS];
static uint8_t strip_led[STRIPS * STRIP_LEDS];
static bool mono_changed, rgb_changed, strips_changed;

// the RGB LEDs as the control set them (Jam palette, JAM_SOLID / PULSE /
// BLINK); rgb[] shows them, blinking and pulsing
struct layer_t
{
  uint8_t colour[RGB_LEDS];
  uint8_t mode[RGB_LEDS];
};
static layer_t control_layer;
static bool blink_on = true;

static uint8_t level_leds[2]; // the level meters, 0..8 LEDs lit

static uint32_t next_update_ms, next_blink_ms, next_strips_ms;

FLASHMEM static void set_mono(unsigned led, uint8_t brightness)
{
  if (led < JAM_MONO_LEDS && mono[led] != brightness) {
    mono[led] = brightness;
    mono_changed = true;
  }
}

FLASHMEM static void set_rgb(unsigned index, uint8_t value)
{
  if (index < RGB_LEDS && rgb[index] != value) {
    rgb[index] = value;
    rgb_changed = true;
  }
}

// what a layer's LED shows now: pulsing full / dim, blinking on / off
FLASHMEM static uint8_t shown(const layer_t& layer, unsigned index)
{
  const uint8_t c = layer.colour[index];
  if (blink_on || layer.mode[index] == JAM_SOLID)
    return c;
  return layer.mode[index] == JAM_PULSE && c >= 4 ? c & ~3 : 0;
}

FLASHMEM static void set_layer(layer_t& layer, unsigned index, uint8_t colour, uint8_t mode)
{
  if (index >= RGB_LEDS)
    return;
  layer.colour[index] = colour;
  layer.mode[index] = mode;
  set_rgb(index, shown(layer, index));
}

// strip as a bar of leds (0..11) from the bottom
FLASHMEM static void set_strip_bar(unsigned strip, unsigned leds, uint8_t value)
{
  for (unsigned i = 0; i < STRIP_LEDS; i++) {
    uint8_t& led = strip_led[strip * STRIP_LEDS + i];
    const uint8_t v = i < leds ? value : 0;
    if (led != v) {
      led = v;
      strips_changed = true;
    }
  }
}

FLASHMEM static void clear(void)
{
  memset(rgb, 0, sizeof rgb);
  memset(mono, 0, sizeof mono);
  memset(strip_led, 0, sizeof strip_led);
  mono_changed = rgb_changed = strips_changed = true;

  memset(&control_layer, 0, sizeof control_layer);
  memset(level_leds, 0, sizeof level_leds);
}

FLASHMEM static void send_report(uint8_t id, const uint8_t* data, unsigned length, bool* changed)
{
  uint8_t report[1 + STRIPS * STRIP_LEDS];
  report[0] = id;
  memcpy(report + 1, data, length);
  *changed = !(*jam_send)(report, 1 + length);
}

FLASHMEM static void update(void)
{
  if (mono_changed)
    send_report(0x80, mono, sizeof mono, &mono_changed);
  if (rgb_changed)
    send_report(0x81, rgb, sizeof rgb, &rgb_changed);
  if (strips_changed)
    send_report(0x82, strip_led, sizeof strip_led, &strips_changed);
}

// ---- for the control (jam_control.h) ----

FLASHMEM bool jam_held(unsigned button)
{
  return button < JAM_BUTTONS && ((buttons[button / 8] >> (button % 8)) & 1);
}

FLASHMEM void jam_pad(unsigned x, unsigned y, uint8_t colour, uint8_t mode)
{
  if (x < 8 && y < 8)
    set_layer(control_layer, RGB_PAD1 + y * 8 + x, colour, mode);
}

FLASHMEM void jam_scene(unsigned n, uint8_t colour, uint8_t mode)
{
  if (n < 8)
    set_layer(control_layer, n, colour, mode);
}

FLASHMEM void jam_group(unsigned n, uint8_t colour, uint8_t mode)
{
  if (n < 8)
    set_layer(control_layer, RGB_GROUP1 + n, colour, mode);
}

FLASHMEM void jam_light(unsigned led, uint8_t brightness)
{
  if (led < JAM_LED_LEVEL_LEFT1) // the level meters are the driver's
    set_mono(led, brightness);
}

FLASHMEM void jam_strip(unsigned strip, unsigned leds, uint8_t colour)
{
  if (strip < STRIPS)
    set_strip_bar(strip, leds < STRIP_LEDS ? leds : STRIP_LEDS, colour);
}

FLASHMEM void jam_clear_grid(void)
{
  for (unsigned i = 0; i < RGB_LEDS; i++)
    set_layer(control_layer, i, 0, JAM_SOLID);
}

// ---- input ----

FLASHMEM static void handle_button(unsigned button, bool on)
{
  events++;
  jam_control_button(button, on);
}

FLASHMEM static void handle_strip(unsigned strip, int position)
{
  events++;
  jam_control_strip(strip, position);
}

// report 1: [0] ID, [1] encoder (low nibble), [2..16] button bits (LSB first)
FLASHMEM static void decode_buttons(const uint8_t* report, unsigned length)
{
  if (length < 2 + BUTTON_BYTES)
    return;

  // all changes of the report, not just the first one
  for (unsigned i = 0; i < BUTTON_BYTES; i++) {
    uint8_t changed = report[2 + i] ^ buttons[i];
    buttons[i] = report[2 + i];
    for (unsigned bit = 0; changed; bit++, changed >>= 1)
      if ((changed & 1) && i * 8 + bit < JAM_BUTTONS)
        handle_button(i * 8 + bit, (report[2 + i] >> bit) & 1);
  }

  const int position = report[1] & 0x0F;
  if (encoder_position >= 0 && position != encoder_position) {
    int steps = (position - encoder_position) & 0x0F;
    if (steps >= 8)
      steps -= 16;
    events++;
    jam_control_encoder(steps);
  }
  encoder_position = position;
}

// report 2: [0] ID, then per strip: time, finger 1, finger 2 (u16 LE)
FLASHMEM static void decode_strips(const uint8_t* report, unsigned length)
{
  if (length < 1 + STRIPS * 6)
    return;

  for (unsigned i = 0; i < STRIPS; i++) {
    const uint8_t* p = report + 1 + i * 6;
    const int position = p[2] | (p[3] << 8);
    if (position != strip_position[i]) {
      strip_position[i] = position;
      handle_strip(i, position != 0 ? (position > STRIP_MAX ? STRIP_MAX : position) : -1);
    }
  }
}

FLASHMEM void maschine_jam_report(const uint8_t* report, unsigned length)
{
  if (jam_send == nullptr || length == 0)
    return;

  switch (report[0]) {
  case 1: decode_buttons(report, length); break;
  case 2: decode_strips(report, length); break;
  default: break;
  }
}

FLASHMEM void maschine_jam_attach(maschine_jam_send_t* send)
{
  jam_send = send;
  memset(buttons, 0, sizeof buttons);
  memset(strip_position, 0, sizeof strip_position);
  encoder_position = -1;
  if (send) {
    clear();
    jam_control_attached();
  }
#ifdef DEBUG
  LOG.println(send ? F("Maschine Jam attached") : F("Maschine Jam detached"));
#endif
}

FLASHMEM bool maschine_jam_attached(void)
{
  return jam_send != nullptr;
}

// ---- output ----

FLASHMEM static void blink(void)
{
  const layer_t& layer = control_layer;
  for (unsigned i = 0; i < RGB_LEDS; i++)
    if (layer.mode[i] != JAM_SOLID)
      set_rgb(i, shown(layer, i));
}

// a level meter from a peak 0..1: 8 LEDs, -42 .. -0.5 dB, falling one LED per update
FLASHMEM static void update_level(unsigned meter, float peak)
{
  static const float THRESHOLD[8] = { 0.008f, 0.032f, 0.063f, 0.126f, 0.251f, 0.5f, 0.708f, 0.944f };
  uint8_t leds = 0;
  while (leds < 8 && peak >= THRESHOLD[leds])
    leds++;
  if (leds < level_leds[meter] && level_leds[meter] > 0)
    leds = level_leds[meter] - 1;
  level_leds[meter] = leds;

  const unsigned first = meter == 0 ? JAM_LED_LEVEL_LEFT1 : JAM_LED_LEVEL_RIGHT1;
  for (unsigned i = 0; i < 8; i++)
    set_mono(first + i, i < leds ? JAM_ON : 0);
}

FLASHMEM void maschine_jam_loop(void)
{
  if (jam_send == nullptr)
    return;

  const uint32_t now = millis();

  if ((int32_t)(now - next_blink_ms) >= 0) {
    next_blink_ms = now + BLINK_MS;
    blink_on = !blink_on;
    blink();
  }

  if ((int32_t)(now - next_strips_ms) >= 0) {
    next_strips_ms = now + STRIPS_MS;
    jam_control_loop();
    // the master level (shares master_peak_l/r with the mixer page's meters)
    update_level(0, master_peak_l.read());
    update_level(1, master_peak_r.read());
  }

  if ((int32_t)(now - next_update_ms) >= 0) {
    next_update_ms = now + UPDATE_MS;
    update();
  }
}

// a decimal number and the blanks after it; false: none
FLASHMEM static bool parse_number(const char** p, unsigned* value)
{
  if (**p < '0' || **p > '9')
    return false;
  for (*value = 0; **p >= '0' && **p <= '9'; (*p)++)
    *value = *value * 10 + (**p - '0');
  while (**p == ' ')
    (*p)++;
  return true;
}

FLASHMEM void maschine_jam_command(const char* args, char* reply, size_t size)
{
  unsigned pad, value;
  while (*args == ' ')
    args++;
  const char* p = args;

  if (*args == '\0')
    snprintf(reply, size, "jam=%s events=%u", jam_send ? "connected" : "none", events);
  else if (strcmp(args, "state") == 0) // test aid
    jam_control_state(reply, size);
  else if (jam_send == nullptr)
    snprintf(reply, size, "no Jam");
  else if (strcmp(args, "test") == 0) {
    for (unsigned i = 0; i < PADS; i++)
      set_rgb(RGB_PAD1 + i, i);
    snprintf(reply, size, "ok");
  } else if (strcmp(args, "clear") == 0) {
    clear();
    snprintf(reply, size, "ok");
  } else if (strncmp(args, "pad ", 4) == 0 && (p = args + 4, parse_number(&p, &pad)) && parse_number(&p, &value) && *p == '\0' && pad < PADS) {
    set_rgb(RGB_PAD1 + pad, value);
    snprintf(reply, size, "ok");
  } else
    snprintf(reply, size, "usage: jam [state|test|clear|pad <0..63> <colour>]");
}

#endif
