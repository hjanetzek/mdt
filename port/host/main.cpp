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
//   mdt [--sd IMAGE] [--scale N] [--headless] [--port N] [--replay KEYS [--replay-delay MS]]
//
#include "Arduino.h"
#include "TeensyTimerTool.h"
#include "hostaudio.h"
#include "hostcontrol.h"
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

static void Usage (const char *pProgram)
{
	fprintf (stderr, "usage: %s [--sd IMAGE] [--scale N] [--headless] [--port N] [--replay KEYS [--replay-delay MS]]\n"
		 "  --port N        UDP control port on 127.0.0.1 (default 5000, 0: none)\n"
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
	std::thread Audio ([] { CMultiCoreSupport::SetThisCore (1); s_Audio.Run (); });

	std::thread Sketch ([]
	{
		CMultiCoreSupport::SetThisCore (0);

		LOGNOTE ("setup()");
		setup ();
		LOGNOTE ("loop()");

		while (true)
		{
			loop ();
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
