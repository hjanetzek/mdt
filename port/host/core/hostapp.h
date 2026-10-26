//
// hostapp.h
//
// The part of a host build's startup that does not depend on the platform.
// The threads stand for the cores of the Circle build:
//   0  sketch: setup(), loop() (host_app_start())
//   1  audio: the platform's audio callback or the null output (CHostAudio)
//   2  the platform's main thread: window, events, control port
//   3  timer service (TeensyTimerTool), input sampling (CMDTInput)
//
#ifndef _hostapp_h
#define _hostapp_h

#include "hostaudio.h"
#include "mdtinput.h"

// on the main thread ("core" 2), before the platform's MIDI and HID devices:
// the virtual Zynthian V4 board and its input, the USB MIDI devices
void host_app_initialize (void);

// the timer (core 3) and sketch (core 0) threads
void host_app_start (void);

CMDTInput *host_app_input (void);
CHostAudio *host_app_audio (void);

#endif
