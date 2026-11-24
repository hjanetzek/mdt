/*
   MicroDexed-touch

   A Native Instruments Maschine Jam (17cc:1500): Maschine's workflows on
   MDT's sequencer (jam_control.cpp, port/MASCHINE_JAM_WORKFLOW_PLAN.md).
   Build flag MASCHINE_JAM. This file is the driver: the HID reports, the
   LEDs (blinking, pulsing), the strips, the level meters (master output).

   The Jam has no MIDI interface, only HID. The platform's USB host driver
   claims its HID interface and connects it here: input reports to
   maschine_jam_report(), output reports through the send function.
   Report layout and LED order from ni-usb/cabl (C) 2015 Vincenzo Pacella,
   MIT license; checked on the device.

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.
*/

#ifndef MASCHINE_JAM_H
#define MASCHINE_JAM_H

#include <stdint.h>
#include <stddef.h>

#ifdef MASCHINE_JAM

// ---- for the platform's USB host driver (loop context) ----

// an output report (report[0] = report ID 0x80..0x82, up to 89 bytes);
// false if not sent (it is sent again with the next change)
typedef bool maschine_jam_send_t(const uint8_t* report, unsigned length);

// a Jam was attached (send) or detached (nullptr)
void maschine_jam_attach(maschine_jam_send_t* send);
// an input report (report[0] = report ID 1 or 2)
void maschine_jam_report(const uint8_t* report, unsigned length);

// ---- MDT ----

void maschine_jam_loop(void);  // from check_midi_devices(): LEDs, blinking, strips
bool maschine_jam_attached(void);

// test aid, e.g. for a control port: "" status, "state" (view, tempo,
// transport, track, tab, mutes, ..., see jam_control_state()), "test"
// (palette on the pads), "clear", "pad <0..63> <colour>"
void maschine_jam_command(const char* args, char* reply, size_t size);

#endif

#endif
