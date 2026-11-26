//
// hidraw.cpp
//
#include "hidraw.h"
#include "hosthid.h"
#include <circle/logger.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <stdint.h>
#include <string>
#include <pthread.h>
#include <thread>
#include <stdio.h>
#include <string.h>

LOGMODULE ("hid");

static const unsigned JamVendor = 0x17CC, JamProduct = 0x1500;

// /dev/hidrawN of the first Jam, "" if none
static std::string FindJam (void)
{
	DIR *pDir = opendir ("/sys/class/hidraw");
	if (!pDir)
	{
		return "";
	}

	std::string Found;
	while (dirent *pEntry = readdir (pDir))
	{
		if (strncmp (pEntry->d_name, "hidraw", 6) != 0)
		{
			continue;
		}

		std::string UEvent = std::string ("/sys/class/hidraw/") + pEntry->d_name + "/device/uevent";
		FILE *pFile = fopen (UEvent.c_str (), "r");
		if (!pFile)
		{
			continue;
		}

		char Line[256];
		unsigned nBus, nVendor, nProduct;
		while (fgets (Line, sizeof Line, pFile))
		{
			if (   sscanf (Line, "HID_ID=%x:%x:%x", &nBus, &nVendor, &nProduct) == 3
			    && nVendor == JamVendor && nProduct == JamProduct)
			{
				Found = std::string ("/dev/") + pEntry->d_name;
			}
		}
		fclose (pFile);

		if (!Found.empty ())
		{
			break;
		}
	}
	closedir (pDir);

	return Found;
}

static bool Write (const uint8_t *pReport, unsigned nLength, void *pParam)
{
	return write ((int) (intptr_t) pParam, pReport, nLength) == (ssize_t) nLength;
}

// looks for a Jam once a second, then reads its input reports
static void RawThread (void)
{
	pthread_setname_np (pthread_self (), "mdt-hidraw");

	bool bWarned = false;

	while (true)
	{
		std::string Path = FindJam ();
		int hRaw = Path.empty () ? -1 : open (Path.c_str (), O_RDWR);
		if (hRaw < 0)
		{
			if (!Path.empty () && !bWarned)
			{
				LOGWARN ("Cannot open %s (permissions? udev rule: KERNEL==\"hidraw*\", "
					 "ATTRS{idVendor}==\"17cc\", MODE=\"0666\")", Path.c_str ());
				bWarned = true;
			}
			sleep (1);
			continue;
		}

		if (!host_hid_raw_attach (Write, (void *) (intptr_t) hRaw))	// the virtual Jam is attached
		{
			close (hRaw);
			sleep (1);
			continue;
		}
		LOGNOTE ("Maschine Jam at %s", Path.c_str ());

		uint8_t Buffer[256];
		while (true)
		{
			int nLength = read (hRaw, Buffer, sizeof Buffer);
			if (nLength <= 0)
			{
				break;			// unplugged
			}

			host_hid_raw_report (Buffer, nLength);
		}

		host_hid_raw_detach ();
		close (hRaw);
		LOGNOTE ("Maschine Jam at %s gone", Path.c_str ());
		bWarned = false;
	}
}

void host_hidraw_start (void)
{
	std::thread (RawThread).detach ();
}

