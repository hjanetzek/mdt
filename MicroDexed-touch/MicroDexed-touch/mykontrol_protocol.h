/*
   MicroDexed-touch

   Host side of the My Kontrol protocol (version 2), for keyboards running
   the open My Kontrol firmware (e.g. the Komplete Kontrol M32): handshake,
   keepalive, controls as events, and knob pages, lights, transport and
   popups for the keyboard's screen and lights. No MDT knowledge (the
   mapping is mykontrol.cpp).
   Protocol: https://github.com/Gori/my-kontrol/blob/main/docs/protocol.md

   The keyboard is a USB MIDI device with two cables: 0 "Keys" (music) and
   1 "DAW" (this protocol). The application hands over the DAW cable's
   messages (on_sysex(), on_channel_message()) and sends the complete SysEx
   messages this class produces (send handler) on the DAW cable.

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.
*/

#ifndef MYKONTROL_PROTOCOL_H
#define MYKONTROL_PROTOCOL_H

#include <stdint.h>

class MyKontrolProtocol
{
public:
  enum EventType
  {
    EventConnected,    // handshake done: send MODES and the full state
    EventDisconnected, // host lost (no answer to HELLO)
    EventView,         // value: the current mode (knob view)
    EventRefresh,      // the keyboard wants the full state again
    EventButton,       // control: control ID, value: 1 pressed, 0 released
    EventKnob,         // control: knob 0.., value: steps (signed)
    EventKnobTouch,    // control: knob 0.., value: 1 touched, 0 released
    EventStripTouch,   // control: 0 pitch, 1 mod, value: 1 / 0
    EventEncoder       // value: steps of the 4D encoder (signed)
  };

  struct Event
  {
    uint8_t type; // EventType
    uint8_t control;
    int16_t value;
  };

  // control IDs (buttons)
  enum Control
  {
    ControlShift, ControlScale, ControlArp, ControlUndo, ControlQuantize,
    ControlIdeas, ControlLoop, ControlMetro, ControlTempo, ControlPlay,
    ControlRec, ControlStop, ControlPresetUp, ControlPresetDown,
    ControlMute, ControlSolo, ControlBrowser, ControlPlugin, ControlTrack,
    ControlOctaveDown, ControlOctaveUp,
    Control4DUp, Control4DLeft, Control4DRight, Control4DDown, Control4DPush,
    ControlPedal
  };

  // knob views (modes)
  enum Mode
  {
    ModePlugin = 0, ModeVolume = 1, ModeClips = 2, ModePan = 3,
    ModeSends = 4, ModeInstrument = 5, ModeHost = 16 // 16..19 host-defined
  };

  enum LightState { LightOff, LightDim, LightOn, LightBlink };

  enum SlotKind { SlotEmpty, SlotContinuous, SlotToggle, SlotEnum };

  // features (HELLO)
  static const unsigned FeatureParameters = 1 << 0;
  static const unsigned Feature4D = 1 << 8;

  // a complete SysEx message (F0 .. F7) for the DAW cable
  typedef void SendHandler(const uint8_t* data, unsigned length, void* param);

  MyKontrolProtocol(const char* name, const char* version,
                    unsigned features = FeatureParameters | Feature4D);

  void set_send_handler(SendHandler* handler, void* param);

  // messages of the DAW cable: a complete SysEx message (with F0 and F7),
  // a channel message (status with channel, data bytes)
  void on_sysex(const uint8_t* data, unsigned length);
  void on_channel_message(uint8_t status, uint8_t data1, uint8_t data2);

  // handshake and keepalive; call often
  void loop(void);

  // next control event, false if none
  bool get_event(Event* event);

  bool is_connected(void) const { return connected; }
  unsigned get_mode(void) const { return mode; }
  bool is_shift(void) const { return shift; }

  // a keyboard was attached or detached: start / forget the session
  void reset(void);
  // end the session (the keyboard returns to its own behaviour at once)
  void bye(void);

  // state for the keyboard (only while connected)
  void send_modes(unsigned count, const uint8_t* ids, const uint8_t* flags, const char* const* names);
  void set_mode(unsigned mode);
  void send_page(unsigned mode, const char* title, const char* subtitle,
                 unsigned bank = 0, unsigned banks = 0); // clears the slots
  void send_slot(unsigned knob, SlotKind kind, const char* name,
                 bool bipolar = false, unsigned steps = 0, const char* group = "");
  void send_value(unsigned knob, unsigned pos, const char* text); // pos 0..16383
  void send_light(unsigned control, LightState state);
  void send_transport(bool playing, bool recording, unsigned tempo10,
                      unsigned beat = 127, unsigned beats_per_bar = 4);
  void send_notify(const char* title, const char* value);
  void send_text(unsigned field, const char* text);

private:
  void post_event(EventType type, unsigned control, int value);
  void send_hello(void);
  void send_command(uint8_t command, const uint8_t* data = nullptr, unsigned length = 0);
  static unsigned put_string(uint8_t* buffer, const char* string, unsigned max);
  static unsigned put_text(uint8_t* buffer, const char* string, unsigned max);

  const char* name;
  const char* version;
  unsigned features;

  SendHandler* send_handler;
  void* send_param;

  static const unsigned EVENT_QUEUE_SIZE = 64; // power of 2
  Event events[EVENT_QUEUE_SIZE];
  unsigned event_in;
  unsigned event_out;

  bool connected;
  bool hello_pending;
  unsigned mode;
  bool shift;
  uint8_t gen; // of the current page
  uint32_t last_send_ms;
  uint32_t last_hello_ms;
};

#endif
