/*
   MicroDexed-touch

   Host side of the My Kontrol protocol, see mykontrol_protocol.h.

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.
*/

#include <Arduino.h>
#include <string.h>
#include "config.h"
#include "mykontrol_protocol.h"

static const uint8_t CONTROL_CHANNEL = 15; // MIDI channel 16

static const uint32_t KEEPALIVE_MS = 500;
static const uint32_t HELLO_RETRY_MS = 2000;

enum
{
  CmdHello = 0x00, CmdIdent = 0x01, CmdHi = 0x02, CmdPing = 0x03, CmdBye = 0x04,
  CmdView = 0x05, CmdRefresh = 0x06, CmdModes = 0x09, CmdSetMode = 0x0A,
  CmdText = 0x10, CmdLight = 0x12, CmdTransport = 0x13, CmdNotify = 0x15,
  CmdPage = 0x20, CmdSlot = 0x21, CmdValue = 0x22
};

static const uint8_t HEADER[] = { 0x7D, 0x4D, 0x4B };

FLASHMEM MyKontrolProtocol::MyKontrolProtocol(const char* name, const char* version, unsigned features)
  : name(name),
    version(version),
    features(features),
    send_handler(nullptr),
    send_param(nullptr),
    event_in(0),
    event_out(0),
    connected(false),
    hello_pending(true),
    mode(ModeInstrument),
    shift(false),
    gen(0),
    last_send_ms(0),
    last_hello_ms(0)
{
}

FLASHMEM void MyKontrolProtocol::set_send_handler(SendHandler* handler, void* param)
{
  send_param = param;
  send_handler = handler;
}

FLASHMEM void MyKontrolProtocol::reset(void)
{
  connected = false;
  hello_pending = true;
  shift = false;
  event_out = event_in;
}

FLASHMEM void MyKontrolProtocol::bye(void)
{
  if (connected)
    send_command(CmdBye);
  connected = false;
  hello_pending = false;
  last_hello_ms = millis(); // no HELLO for a while
}

FLASHMEM void MyKontrolProtocol::loop(void)
{
  const uint32_t now = millis();

  if (!connected && (hello_pending || now - last_hello_ms >= HELLO_RETRY_MS))
    send_hello();

  if (connected && now - last_send_ms >= KEEPALIVE_MS)
    send_command(CmdPing);
}

FLASHMEM bool MyKontrolProtocol::get_event(Event* event)
{
  if (event_out == event_in)
    return false;

  *event = events[event_out];
  event_out = (event_out + 1) & (EVENT_QUEUE_SIZE - 1);
  return true;
}

FLASHMEM void MyKontrolProtocol::on_sysex(const uint8_t* data, unsigned length)
{
  // F0 7D 4D 4B cmd ... F7
  if (length > 0 && data[0] == 0xF0)
  {
    data++;
    length--;
  }
  if (length > 0 && data[length - 1] == 0xF7)
    length--;
  if (length < 4 || memcmp(data, HEADER, sizeof HEADER) != 0)
    return;

  const uint8_t command = data[3];
  data += 4;
  length -= 4;

  switch (command)
  {
  case CmdHi:
    // a new session, or the keyboard lost us: handshake (again)
    if (connected)
    {
      connected = false;
      post_event(EventDisconnected, 0, 0);
    }
    send_hello();
    break;

  case CmdIdent:
    if (length >= 9)
    {
      mode = data[8];
#ifdef DEBUG
      LOG.printf("My Kontrol connected: board %u, firmware %u.%u.%u, %u keys\n",
                 data[1], data[2], data[3], data[4], data[5]);
#endif
    }
    connected = true;
    post_event(EventConnected, 0, 0);
    break;

  case CmdView:
    if (length >= 1)
    {
      mode = data[0];
      post_event(EventView, 0, mode);
    }
    break;

  case CmdRefresh:
    post_event(EventRefresh, 0, 0);
    break;

  default:
    break;
  }
}

FLASHMEM void MyKontrolProtocol::on_channel_message(uint8_t status, uint8_t data1, uint8_t data2)
{
  if ((status & 0x0F) != CONTROL_CHANNEL)
    return;

  const uint8_t type = status & 0xF0;
  data1 &= 0x7F;
  data2 &= 0x7F;

  if (type == 0x90 || type == 0x80)
  {
    const int on = type == 0x90 && data2 != 0;
    if (data1 < 0x40)
    {
      if (data1 == ControlShift)
        shift = on;
      post_event(EventButton, data1, on);
    }
    else if (data1 < 0x48)
      post_event(EventKnobTouch, data1 - 0x40, on);
    else if (data1 < 0x4A)
      post_event(EventStripTouch, data1 - 0x48, on);
  }
  else if (type == 0xB0)
  {
    // relative, signed bit: 1..63 = +n, 65..127 = -(v - 64)
    const int steps = data2 < 64 ? data2 : -(data2 - 64);
    if (data1 >= 0x10 && data1 < 0x18)
      post_event(EventKnob, data1 - 0x10, steps);
    else if (data1 == 0x30)
      post_event(EventEncoder, 0, steps);
  }
}

FLASHMEM void MyKontrolProtocol::post_event(EventType type, unsigned control, int value)
{
  const unsigned next = (event_in + 1) & (EVENT_QUEUE_SIZE - 1);
  if (next == event_out)
    return;

  events[event_in].type = type;
  events[event_in].control = control;
  events[event_in].value = value;
  event_in = next;
}

FLASHMEM void MyKontrolProtocol::send_hello(void)
{
  uint8_t data[3 + 25 + 17];
  unsigned n = 0;
  data[n++] = 2; // protocol version
  data[n++] = (features >> 7) & 0x7F;
  data[n++] = features & 0x7F;
  n += put_string(data + n, name, 24);
  n += put_string(data + n, version, 16);
  send_command(CmdHello, data, n);

  hello_pending = false;
  last_hello_ms = millis();
}

FLASHMEM void MyKontrolProtocol::send_modes(unsigned count, const uint8_t* ids, const uint8_t* flags,
                                   const char* const* names)
{
  uint8_t data[1 + 8 * 19];
  if (count > 8)
    count = 8;
  unsigned n = 0;
  data[n++] = count;
  for (unsigned i = 0; i < count; i++)
  {
    data[n++] = ids[i];
    data[n++] = flags[i];
    n += put_string(data + n, names[i], 16);
  }
  send_command(CmdModes, data, n);
}

FLASHMEM void MyKontrolProtocol::set_mode(unsigned new_mode)
{
  const uint8_t data = new_mode;
  send_command(CmdSetMode, &data, 1);
}

FLASHMEM void MyKontrolProtocol::send_page(unsigned page_mode, const char* title, const char* subtitle,
                                  unsigned bank, unsigned banks)
{
  gen = gen >= 127 ? 1 : gen + 1;

  uint8_t data[4 + 2 * 25];
  unsigned n = 0;
  data[n++] = gen;
  data[n++] = page_mode;
  data[n++] = bank;
  data[n++] = banks;
  n += put_string(data + n, title, 24);
  n += put_string(data + n, subtitle, 24);
  send_command(CmdPage, data, n);
}

FLASHMEM void MyKontrolProtocol::send_slot(unsigned knob, SlotKind kind, const char* slot_name,
                                  bool bipolar, unsigned steps, const char* group)
{
  uint8_t data[10 + 25 + 17];
  unsigned n = 0;
  data[n++] = gen;
  data[n++] = knob;
  data[n++] = kind;
  data[n++] = bipolar ? 1 : 0;
  data[n++] = steps;
  data[n++] = 0; // default (none)
  data[n++] = 0;
  data[n++] = 0; // colour: none
  data[n++] = 0;
  data[n++] = 0;
  n += put_string(data + n, slot_name, 24);
  n += put_string(data + n, group, 16);
  send_command(CmdSlot, data, n);
}

FLASHMEM void MyKontrolProtocol::send_value(unsigned knob, unsigned pos, const char* text)
{
  if (pos > 16383)
    pos = 16383;

  uint8_t data[4 + 25];
  unsigned n = 0;
  data[n++] = gen;
  data[n++] = knob;
  data[n++] = pos >> 7;
  data[n++] = pos & 0x7F;
  n += put_string(data + n, text, 24);
  send_command(CmdValue, data, n);
}

FLASHMEM void MyKontrolProtocol::send_light(unsigned control, LightState state)
{
  const uint8_t data[] = { (uint8_t)control, (uint8_t)state };
  send_command(CmdLight, data, sizeof data);
}

FLASHMEM void MyKontrolProtocol::send_transport(bool playing, bool recording, unsigned tempo10,
                                       unsigned beat, unsigned beats_per_bar)
{
  const uint8_t data[] = { (uint8_t)((playing ? 1 : 0) | (recording ? 2 : 0)),
                           (uint8_t)((tempo10 >> 7) & 0x7F), (uint8_t)(tempo10 & 0x7F),
                           (uint8_t)beat, (uint8_t)beats_per_bar, 0 };
  send_command(CmdTransport, data, sizeof data);
}

FLASHMEM void MyKontrolProtocol::send_notify(const char* title, const char* value)
{
  uint8_t data[2 * 24 + 1];
  unsigned n = put_text(data, title, 24);
  data[n++] = 0;
  n += put_text(data + n, value, 24);
  send_command(CmdNotify, data, n);
}

FLASHMEM void MyKontrolProtocol::send_text(unsigned field, const char* text)
{
  uint8_t data[1 + 24];
  data[0] = field;
  const unsigned n = 1 + put_text(data + 1, text, 24);
  send_command(CmdText, data, n);
}

// F0 7D 4D 4B cmd data F7
FLASHMEM void MyKontrolProtocol::send_command(uint8_t command, const uint8_t* data, unsigned length)
{
  if (send_handler == nullptr)
    return;

  uint8_t message[256];
  unsigned n = 0;
  message[n++] = 0xF0;
  memcpy(message + n, HEADER, sizeof HEADER);
  n += sizeof HEADER;
  message[n++] = command;
  for (unsigned i = 0; i < length && n < sizeof message - 1; i++)
    message[n++] = data[i] & 0x7F;
  message[n++] = 0xF7;

  (*send_handler)(message, n, send_param);
  last_send_ms = millis();
}

// ASCII (other characters as '?'), at most max characters
FLASHMEM unsigned MyKontrolProtocol::put_text(uint8_t* buffer, const char* string, unsigned max)
{
  unsigned n = 0;
  for (; string[n] && n < max; n++)
  {
    const char c = string[n];
    buffer[n] = c >= 0x20 && c < 0x7F ? c : '?';
  }
  return n;
}

// length byte, then the text
FLASHMEM unsigned MyKontrolProtocol::put_string(uint8_t* buffer, const char* string, unsigned max)
{
  const unsigned n = put_text(buffer + 1, string, max);
  buffer[0] = n;
  return 1 + n;
}
