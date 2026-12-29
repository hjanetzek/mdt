//
// hostapp.cpp
//
#include "hostapp.h"
#include "hosthid.h"
#include "hoststatus.h"
#include "mdtusbmidi.h"
#include "zynmcp.h"
#include "virtual_input.h"
#include "Arduino.h"
#include "TeensyTimerTool.h"
#include <circle/logger.h>
#include <circle/multicore.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>
#include <pthread.h>
#include <unistd.h>

LOGMODULE ("mdt");

bool seq_any_running (void);	// MDT's sequencer.h: the sequencer or the Ambient Garden plays
bool wav_recording_active (void);	// MDT's UI.cpp: the WAV recorder takes the master output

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
	CHostAudio::Wake ();	// before the sketch can see the event (the idle gate)
	{
		std::lock_guard<std::mutex> Guard (s_InputLock);
		s_InputEvents.push_back (Event);
	}
	host_app_wake ();
}

// the sketch's pace: MDT polls in loop() (and handles one MIDI message per
// device and loop()), on the Teensy as fast as it can; here every 200 us
// after input, else once per ms (lcdml_menu_control() alone costs ~10 us
// per loop() on a desktop CPU, several times that on a phone); while the
// audio graph is idle (CHostAudio::IsIdle()) every 10 ms: nothing plays,
// input wakes the loop at once (host_app_wake())
static const unsigned ActiveMs = 100;		// full rate after input
static const unsigned ActiveSleepUs = 200;
static const unsigned IdleSleepUs = 1000;
static const unsigned DSPIdleSleepUs = 10000;

static std::mutex s_WakeLock;
static std::condition_variable s_WakeCondition;
static bool s_bWake = false;
static std::atomic<uint32_t> s_nActiveUntil {0};	// millis()

void host_app_wake (void)
{
	CHostAudio::Wake ();
	host_app_wake_sketch ();
}

void host_app_wake_sketch (void)
{
	s_nActiveUntil.store (millis () + ActiveMs, std::memory_order_relaxed);

	{
		std::lock_guard<std::mutex> Guard (s_WakeLock);
		if (s_bWake)
		{
			return;
		}
		s_bWake = true;
	}
	s_WakeCondition.notify_one ();
}

static void SketchSleep (void)
{
	bool bActive = (int32_t) (s_nActiveUntil.load (std::memory_order_relaxed) - millis ()) > 0;

	unsigned nSleepUs = bActive ? ActiveSleepUs : s_Audio.IsIdle () ? DSPIdleSleepUs : IdleSleepUs;

	std::unique_lock<std::mutex> Guard (s_WakeLock);
	if (!s_bWake)
	{
		s_WakeCondition.wait_for (Guard, std::chrono::microseconds (nSleepUs),
					  [] { return s_bWake; });
	}
	s_bWake = false;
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
		switch (Event.Type)
		{
		case TInputEvent::Turn:		virtual_input_turn (Event.nValue, Event.nSteps);	break;
		case TInputEvent::Push:		virtual_input_push (Event.nValue);			break;
		case TInputEvent::LongPush:	virtual_input_push (Event.nValue, true);		break;
		case TInputEvent::Shortcut:	virtual_input_shortcut (Event.nValue);			break;
		}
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

static void (*s_pSetupHandler) (void);

void host_app_set_setup_handler (void (*pHandler) (void))
{
	s_pSetupHandler = pHandler;
}

void host_app_start (void)
{
	host_status_start ();

	std::thread ([] { pthread_setname_np (pthread_self (), "mdt-timer");
			    CMultiCoreSupport::SetThisCore (3); arduino_timer_run (); }).detach ();

	std::thread ([]
	{
		pthread_setname_np (pthread_self (), "mdt-sketch");
		CMultiCoreSupport::SetThisCore (0);

		arduino_set_idle_handler (IdleHandler);

		LOGNOTE ("setup()");
		setup ();
		if (s_pSetupHandler)
		{
			(*s_pSetupHandler) ();
		}
		LOGNOTE ("loop()");

		while (true)
		{
			s_Audio.WaitResume ();	// a waking input after the output's suspend
			loop ();
			CMDTInput::DeliverShortcut ();
			DeliverInput ();
			s_pUSBMIDI->Process ();
			host_hid_process ();
			if (seq_any_running () || wav_recording_active ())
			{
				CHostAudio::Wake ();	// it plays without input, or the recorder needs
							// every block (silence too): no idle gate
			}
			yield ();
			SketchSleep ();	// the sketch polls, spare the CPU
		}
	}).detach ();
}

CMDTInput *host_app_input (void)
{
	return &s_Input;
}

CZynMCP23017 *host_app_mcp (void)
{
	return &s_MCP;
}

CHostAudio *host_app_audio (void)
{
	return &s_Audio;
}
