//
// hosthid.cpp
//
#include "hosthid.h"
#include "maschine_jam.h"
#include <circle/logger.h>
#include <sys/socket.h>
#include <poll.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <stdio.h>
#include <string.h>

LOGMODULE ("hid");

static const unsigned JamVendor = 0x17CC, JamProduct = 0x1500;

// one Jam: virtual (control port) or real (hidraw)
enum TSource { SourceNone, SourceVirtual, SourceRaw };

static std::mutex s_Lock;
static TSource s_Source = SourceNone;		// attached device
static bool s_bDelivered;			// attach state MDT knows
static sockaddr_in s_Sender;			// SourceVirtual
static int s_hSocket = -1;
static int s_hRaw = -1;				// SourceRaw
static std::string s_RawPath;
static std::deque<std::vector<uint8_t>> s_Reports;

static bool ParseHex (const char *p, std::vector<uint8_t> *pData)
{
	while (*p == ' ')
	{
		p++;
	}

	for (; p[0] && p[1]; p += 2)
	{
		unsigned nByte;
		if (sscanf (p, "%2x", &nByte) != 1)
		{
			return false;
		}
		pData->push_back (nByte);
	}

	return *p == '\0' && !pData->empty ();
}

static bool SameSender (const sockaddr_in &a, const sockaddr_in &b)
{
	return a.sin_addr.s_addr == b.sin_addr.s_addr && a.sin_port == b.sin_port;
}

void host_vhid_command (const char *pArgs, const sockaddr_in &Sender, int hSocket, std::string *pReply)
{
	std::lock_guard<std::mutex> Guard (s_Lock);

	unsigned nVendor, nProduct;
	if (sscanf (pArgs, "attach %x:%x", &nVendor, &nProduct) == 2)
	{
		if (nVendor != JamVendor || nProduct != JamProduct)
		{
			*pReply = "error: unknown device (supported: 17cc:1500 Maschine Jam)";
		}
		else if (s_Source != SourceNone)
		{
			*pReply = "error: a Jam is attached already";
		}
		else
		{
			s_Source = SourceVirtual;
			s_Sender = Sender;
			s_hSocket = hSocket;
			s_Reports.clear ();
			LOGNOTE ("Virtual HID device %04x:%04x attached", nVendor, nProduct);
			*pReply = "ok";
		}
	}
	else if (strcmp (pArgs, "detach") == 0)
	{
		if (s_Source == SourceVirtual && SameSender (Sender, s_Sender))
		{
			s_Source = SourceNone;
			LOGNOTE ("Virtual HID device detached");
		}
		*pReply = "ok";
	}
	else if (strncmp (pArgs, "send ", 5) == 0)
	{
		std::vector<uint8_t> Report;
		if (s_Source != SourceVirtual || !SameSender (Sender, s_Sender))
		{
			*pReply = "error: not attached";
		}
		else if (!ParseHex (pArgs + 5, &Report))
		{
			*pReply = "error: hex bytes expected";
		}
		else
		{
			s_Reports.push_back (Report);
			*pReply = "ok";
		}
	}
	else
	{
		*pReply = "usage: vhid attach VVVV:PPPP | send HEX | detach";
	}
}

// ---- hidraw ----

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

// looks for a Jam once a second, then reads its input reports
static void RawThread (void)
{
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

		{
			std::lock_guard<std::mutex> Guard (s_Lock);
			if (s_Source != SourceNone)		// the virtual Jam is attached
			{
				close (hRaw);
				hRaw = -1;
			}
			else
			{
				s_Source = SourceRaw;
				s_hRaw = hRaw;
				s_RawPath = Path;
				s_Reports.clear ();
			}
		}
		if (hRaw < 0)
		{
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

			std::lock_guard<std::mutex> Guard (s_Lock);
			s_Reports.emplace_back (Buffer, Buffer + nLength);
		}

		{
			std::lock_guard<std::mutex> Guard (s_Lock);
			s_Source = SourceNone;
			s_hRaw = -1;
		}
		close (hRaw);
		LOGNOTE ("Maschine Jam at %s gone", Path.c_str ());
		bWarned = false;
	}
}

void host_hid_start (void)
{
	std::thread (RawThread).detach ();
}

// ---- to and from MDT (sketch thread) ----

// an output report from MDT
static bool SendHandler (const uint8_t *pReport, unsigned nLength)
{
	std::lock_guard<std::mutex> Guard (s_Lock);

	if (s_Source == SourceRaw)
	{
		return write (s_hRaw, pReport, nLength) == (ssize_t) nLength;
	}

	if (s_Source != SourceVirtual)
	{
		return false;
	}

	std::string Text = "vhid ";
	char Hex[3];
	for (unsigned i = 0; i < nLength; i++)
	{
		snprintf (Hex, sizeof Hex, "%02X", pReport[i]);
		Text += Hex;
	}
	sendto (s_hSocket, Text.data (), Text.size (), 0, (const sockaddr *) &s_Sender, sizeof s_Sender);

	return true;
}

void host_hid_process (void)
{
	bool bAttached;
	std::deque<std::vector<uint8_t>> Reports;
	{
		std::lock_guard<std::mutex> Guard (s_Lock);
		bAttached = s_Source != SourceNone;
		Reports.swap (s_Reports);
	}

	if (bAttached != s_bDelivered)
	{
		s_bDelivered = bAttached;
		maschine_jam_attach (bAttached ? SendHandler : nullptr);
	}

	if (bAttached)
	{
		for (const std::vector<uint8_t> &Report : Reports)
		{
			maschine_jam_report (Report.data (), Report.size ());
		}
	}
}
