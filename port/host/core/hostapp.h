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

// called on the sketch's thread when setup() has returned, before its first
// loop() (e.g. to lock the memory, linux/memlock.h); set before host_app_start()
void host_app_set_setup_handler (void (*pHandler) (void));

CMDTInput *host_app_input (void);
class CZynMCP23017;
CZynMCP23017 *host_app_mcp (void);	// before host_app_initialize(): a real board (linux/zynboard.h)

// input for the sketch arrived (any thread): its loop runs at full rate for a
// while; idle, it runs once per millisecond (every 10 ms while the audio
// graph is idle, CHostAudio::SetIdle()). Also wakes the audio graph
// (CHostAudio::Wake()): call it before the sketch can see the input, or call
// CHostAudio::Wake() first.
void host_app_wake (void);
// the same for input that plays nothing (control port queries): the audio
// graph stays idle
void host_app_wake_sketch (void);

CHostAudio *host_app_audio (void);

// on-screen controls (any thread), carried out by MDT's virtual input
// (virtual_input.h) in the sketch's loop
enum THostEncoder { HostEncoderRight = 0, HostEncoderLeft = 1 };	// = ENC_R, ENC_L
void host_input_turn (THostEncoder Encoder, int nSteps);		// > 0: clockwise
void host_input_push (THostEncoder Encoder, bool bLong);
void host_input_shortcut (unsigned nButton);				// 1..4: S1..S4

#endif
