/*
   MicroDexed-touch

   Native Instruments keyboards running the open My Kontrol firmware
   (https://github.com/Gori/my-kontrol; first the Komplete Kontrol M32) as
   MDT's controller, on the USB host port. Build flag MY_KONTROL.

   The keyboard is a USB MIDI device ("My Kontrol ..."): cable 0 "Keys"
   plays MDT, cable 1 "DAW" carries the protocol (mykontrol_protocol.h).
    - knob views (M / S, Plug-in): "Instrument" = keys and knobs follow the
      instrument the current page edits; "Channel" = a fixed MIDI channel,
      Preset up / down select it
    - knobs 1..8 (endless): volume, pan, reverb, chorus, delay, cutoff,
      resonance, modulation of the routed channel, shown with names and
      values on the keyboard's screen
    - 4D: turn = right encoder (Shift: left), push = right push, left =
      back (left push), right = right push, up / down = left encoder
    - buttons: Undo = main menu, Browser = the page of the instrument on the
      routed channel (again: the next one on that channel), Loop = pattern
      editor, Quantize = song, Ideas = live sequencer, Metro = mixer,
      Rec = arpeggiator, Play / Stop = sequencer, Shift + Mute = mute matrix,
      Preset up / down = previous / next preset of the instrument (Dexed
      voice, braids preset; microsynth, epiano and drum kit from the
      performances; Channel view: the channel)
    - lights and transport: Play, Rec, tempo
   Note-offs go to the channel their note-on went to. Other USB MIDI
   devices are not affected.

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.
*/

#ifndef MYKONTROL_H
#define MYKONTROL_H

#include <stdint.h>
#include <stddef.h>

#ifdef MY_KONTROL

// In the USB host MIDI handlers (midi_devices.cpp): a channel message
// (type: midi::MidiType, channel 1..16). False if consumed (the keyboard's
// DAW cable); from its Keys cable the channel is rewritten to the routed one.
bool mykontrol_filter(uint8_t type, uint8_t* channel, uint8_t data1, uint8_t data2);
// a SysEx message (F0 .. F7); true if consumed (the keyboard's DAW cable)
bool mykontrol_sysex(const uint8_t* data, unsigned length);

void mykontrol_loop(void);   // from check_midi_devices()
void mykontrol_bye(void);    // before a reboot or exit: the keyboard returns at once

// one status line ("mykontrol connected mode=5 out=1 target=DX1")
void mykontrol_status(char* text, size_t size);

#endif

#endif
