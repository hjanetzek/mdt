//
// main.cpp
//
// MicroDexed-touch on the Linux desktop (see LINUX_BUILD_PLAN.md). The
// threads stand for the cores of the Circle build:
//   0  sketch: setup(), loop()
//   1  audio (CHostAudio)
//   2  main thread: SDL window and events (hostwindow.h)
//   3  timer service (TeensyTimerTool), input sampling (CMDTInput)
//
//   mdt [options], see Usage()
//
#include "Arduino.h"
#include "TeensyTimerTool.h"
#include "hostaudio.h"
#include "hostcontrol.h"
#include "hostmidi.h"
#include "hosthid.h"
#include "mdtusbmidi.h"
#include "hostwindow.h"
#include "mdtinput.h"
#include "zynmcp.h"
#include <circle/logger.h>
#include <circle/multicore.h>
#include <thread>
#include <unistd.h>

LOGMODULE ("mdt");

void host_sd_image (const char *pPath);		// diskio_host.cpp

static CHostAudio s_Audio;

// the virtual Zynthian V4 board (hostboard.h)
static CI2CMaster s_I2CMaster (1);
static CZynMCP23017 s_MCP (&s_I2CMaster);
static CMDTInput s_Input (&s_MCP);

// MIDI devices (hostmidi.h) and the My Kontrol support, as on the Pi;
// created in main(): CMDTUSBMIDI collects the sketch's static MIDIDevice
// objects
static CMDTUSBMIDI *s_pUSBMIDI;

static void IdleHandler (void)		// from yield() and delay() on core 0
{
	s_pUSBMIDI->Process ();
}

static void Usage (const char *pProgram)
{
	fprintf (stderr, "usage: %s [options]\n"
		 "  --sd IMAGE      SD card image (tools/mksdimage.sh)\n"
		 "  --scale N       window scale (default 2)\n"
		 "  --headless      no window (and no audio output unless --audio)\n"
		 "  --audio, --no-audio  SDL audio output (default: on with a window)\n"
		 "  --audio-buffer N     frames per SDL audio buffer (default 256)\n"
		 "  --record FILE   test aid: write the audio output to a WAV file\n"
		 "  --port N        UDP control port on 127.0.0.1 (default 5000, 0: none)\n"
		 "  --midi-connect PATTERNS  also connect ALSA clients whose name contains one of\n"
		 "                  these comma separated patterns (default: hardware only)\n"
		 "  --midi-trace    log the messages to and from ALSA MIDI devices\n"
		 "  --no-alsa       no ALSA sequencer and hidraw (virtual MIDI and HID devices only)\n"
		 "  --replay KEYS   test aid: comma separated SDL key names and touch:X:Y (canvas\n"
		 "                  pixels), e.g. F1,Down,Return,touch:240:200\n"
		 "keys:\n%s", pProgram, CHostWindow::Help);
}

int main (int argc, char **argv)
{
	unsigned nScale = 2;
	bool bHeadless = false;
	const char *pReplay = nullptr;
	unsigned nReplayDelayMs = 5000;
	unsigned nPort = 5000;
	int nAudio = -1;		// -1: default
	unsigned nAudioBuffer = 256;
	const char *pRecord = nullptr;
	const char *pMIDIConnect = nullptr;
	bool bALSA = true;
	for (int i = 1; i < argc; i++)
	{
		if (strcmp (argv[i], "--sd") == 0 && i + 1 < argc)
		{
			host_sd_image (argv[++i]);
		}
		else if (strcmp (argv[i], "--scale") == 0 && i + 1 < argc)
		{
			nScale = atoi (argv[++i]);
		}
		else if (strcmp (argv[i], "--headless") == 0)
		{
			bHeadless = true;
		}
		else if (strcmp (argv[i], "--audio") == 0 || strcmp (argv[i], "--no-audio") == 0)
		{
			nAudio = strcmp (argv[i], "--audio") == 0;
		}
		else if (strcmp (argv[i], "--audio-buffer") == 0 && i + 1 < argc)
		{
			nAudioBuffer = atoi (argv[++i]);
		}
		else if (strcmp (argv[i], "--record") == 0 && i + 1 < argc)
		{
			pRecord = argv[++i];
		}
		else if (strcmp (argv[i], "--midi-trace") == 0)
		{
			host_midi_trace (true);
		}
		else if (strcmp (argv[i], "--midi-connect") == 0 && i + 1 < argc)
		{
			pMIDIConnect = argv[++i];
		}
		else if (strcmp (argv[i], "--no-alsa") == 0)
		{
			bALSA = false;
		}
		else if (strcmp (argv[i], "--port") == 0 && i + 1 < argc)
		{
			nPort = atoi (argv[++i]);
		}
		else if (strcmp (argv[i], "--replay") == 0 && i + 1 < argc)
		{
			pReplay = argv[++i];
		}
		else if (strcmp (argv[i], "--replay-delay") == 0 && i + 1 < argc)
		{
			nReplayDelayMs = atoi (argv[++i]);
		}
		else
		{
			Usage (argv[0]);

			return 1;
		}
	}

	CMultiCoreSupport::SetThisCore (2);

	if (!s_Input.Initialize ())
	{
		LOGERR ("No encoders and switches");
	}

	s_pUSBMIDI = new CMDTUSBMIDI (nullptr);
	if (bALSA)
	{
		host_midi_start (pMIDIConnect);
		host_hid_start ();
	}

	CHostControl Control (&s_Input, &s_Audio);
	if (nPort)
	{
		Control.Initialize (nPort);
	}

	CHostWindow Window (&s_Input);
	if (!bHeadless && !Window.Initialize (nScale ? nScale : 1))
	{
		return 1;
	}

	std::thread Timer ([] { CMultiCoreSupport::SetThisCore (3); arduino_timer_run (); });
	if (pRecord)
	{
		s_Audio.SetRecordFile (pRecord);
	}
	if (nAudio < 0)
	{
		nAudio = !bHeadless;
	}
	if (!nAudio || !s_Audio.StartSDL (nAudioBuffer))
	{
		LOGNOTE ("No audio output");
		std::thread ([] { s_Audio.RunNull (); }).detach ();
	}

	std::thread Sketch ([]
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
			usleep (200);	// the sketch polls, spare the desktop's CPU
		}
	});

	if (bHeadless)
	{
		while (true)
		{
			Control.Poll ();
			usleep (10000);
		}
	}

	Window.SetPollHandler ([] (void *pParam) { static_cast<CHostControl *> (pParam)->Poll (); }, &Control);

	if (pReplay)
	{
		Window.SetReplay (pReplay, nReplayDelayMs);
	}

	Window.Run ();

	_exit (0);		// the other threads do not return
}
