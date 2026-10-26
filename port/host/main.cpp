//
// main.cpp
//
// MicroDexed-touch on the Linux desktop (see LINUX_BUILD_PLAN.md). The
// threads stand for the cores of the Circle build:
//   0  sketch: setup(), loop()
//   1  audio (CHostAudio)
//   2  main thread (later: SDL window and events)
//   3  timer service (TeensyTimerTool)
//
//   mdt [--sd IMAGE]
//
#include "Arduino.h"
#include "TeensyTimerTool.h"
#include "hostaudio.h"
#include <circle/logger.h>
#include <circle/multicore.h>
#include <thread>
#include <unistd.h>

LOGMODULE ("mdt");

void host_sd_image (const char *pPath);		// diskio_host.cpp

static CHostAudio s_Audio;

// hooks of the MicroDexed-touch patches, step 2: the SDL window
extern "C" int circle_touch_read (int *pX, int *pY)
{
	return 0;
}

extern "C" int circle_take_shortcut (void)
{
	return 0;
}

int main (int argc, char **argv)
{
	for (int i = 1; i < argc; i++)
	{
		if (strcmp (argv[i], "--sd") == 0 && i + 1 < argc)
		{
			host_sd_image (argv[++i]);
		}
		else
		{
			fprintf (stderr, "usage: %s [--sd IMAGE]\n", argv[0]);

			return 1;
		}
	}

	CMultiCoreSupport::SetThisCore (2);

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
		}
	});

	while (true)
	{
		sleep (10);
		LOGNOTE ("audio blocks=%u underruns=%u", s_Audio.GetBlocks (), s_Audio.GetUnderruns ());
	}

	return 0;
}
