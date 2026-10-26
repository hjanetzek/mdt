//
// hostapp.cpp
//
#include "hostapp.h"
#include "hosthid.h"
#include "mdtusbmidi.h"
#include "zynmcp.h"
#include "Arduino.h"
#include "TeensyTimerTool.h"
#include <circle/logger.h>
#include <circle/multicore.h>
#include <thread>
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
