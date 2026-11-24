//
// hostapp.cpp
//
#include "hostapp.h"
#include "hosthid.h"
#include "mdtusbmidi.h"
#include "zynmcp.h"
#if __has_include("virtual_input.h")
#include "virtual_input.h"
#define MDT_VIRTUAL_INPUT
#endif
#include "Arduino.h"
#include "TeensyTimerTool.h"
#include <circle/logger.h>
#include <circle/multicore.h>
#include <mutex>
#include <thread>
#include <vector>
#include <unistd.h>

LOGMODULE ("mdt");

static CHostAudio s_Audio;

// the virtual Zynthian V4 board (hostboard.h)
static CI2CMaster s_I2CMaster (1);
static CZynMCP23017 s_MCP (&s_I2CMaster);
static CMDTInput s_Input (&s_MCP);

// MIDI devices (hostmidi.h) as on the Pi; created in host_app_initialize():
// CMDTUSBMIDI collects the sketch's static MIDIDevice objects
static CMDTUSBMIDI *s_pUSBMIDI;

// on-screen controls waiting for the sketch's loop
struct TInputEvent
{
	enum { Turn, Push, LongPush, Shortcut } Type;
	int nValue;		// encoder, steps or button
	int nSteps;
};
static std::mutex s_InputLock;
static std::vector<TInputEvent> s_InputEvents;

static void PostInput (const TInputEvent &Event)
{
	std::lock_guard<std::mutex> Guard (s_InputLock);
	s_InputEvents.push_back (Event);
}

void host_input_turn (THostEncoder Encoder, int nSteps)
{
	PostInput ({TInputEvent::Turn, Encoder, nSteps});
}

void host_input_push (THostEncoder Encoder, bool bLong)
{
	PostInput ({bLong ? TInputEvent::LongPush : TInputEvent::Push, Encoder, 0});
}

void host_input_shortcut (unsigned nButton)
{
	PostInput ({TInputEvent::Shortcut, (int) nButton, 0});
}

static void DeliverInput (void)
{
	std::vector<TInputEvent> Events;
	{
		std::lock_guard<std::mutex> Guard (s_InputLock);
		Events.swap (s_InputEvents);
	}

	for (const TInputEvent &Event : Events)
	{
#ifdef MDT_VIRTUAL_INPUT
		switch (Event.Type)
		{
		case TInputEvent::Turn:		virtual_input_turn (Event.nValue, Event.nSteps);	break;
		case TInputEvent::Push:		virtual_input_push (Event.nValue);			break;
		case TInputEvent::LongPush:	virtual_input_push (Event.nValue, true);		break;
		case TInputEvent::Shortcut:	virtual_input_shortcut (Event.nValue);			break;
		}
#else
		// MDT without virtual input: shortcuts through its Circle hook, no
		// turns and pushes (only the Android front end posts them)
		if (Event.Type == TInputEvent::Shortcut)
		{
			CMDTInput::PostShortcut (Event.nValue);
		}
#endif
	}
}

static void IdleHandler (void)		// from yield() and delay() on core 0
{
	s_pUSBMIDI->Process ();
}

void host_app_initialize (void)
{
	CMultiCoreSupport::SetThisCore (2);

	if (!s_Input.Initialize ())
	{
		LOGERR ("No encoders and switches");
	}

	s_pUSBMIDI = new CMDTUSBMIDI (nullptr);
}

void host_app_start (void)
{
	std::thread ([] { CMultiCoreSupport::SetThisCore (3); arduino_timer_run (); }).detach ();

	std::thread ([]
	{
		CMultiCoreSupport::SetThisCore (0);

		arduino_set_idle_handler (IdleHandler);

		LOGNOTE ("setup()");
		setup ();
		LOGNOTE ("loop()");

		while (true)
		{
			loop ();
			CMDTInput::DeliverShortcut ();
			DeliverInput ();
			s_pUSBMIDI->Process ();
			host_hid_process ();
			yield ();
			usleep (200);	// the sketch polls, spare the CPU
		}
	}).detach ();
}

CMDTInput *host_app_input (void)
{
	return &s_Input;
}

CHostAudio *host_app_audio (void)
{
	return &s_Audio;
}
