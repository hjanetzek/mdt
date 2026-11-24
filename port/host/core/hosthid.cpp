//
// hosthid.cpp
//
#include "hosthid.h"
#if __has_include("maschine_jam.h")
#include "maschine_jam.h"
#define MDT_MASCHINE_JAM
#endif
#include <circle/logger.h>
#include <sys/socket.h>
#include <deque>
#include <mutex>
#include <string>
#include <vector>
#include <stdio.h>
#include <string.h>

LOGMODULE ("hid");

static const unsigned JamVendor = 0x17CC, JamProduct = 0x1500;

// one Jam: virtual (control port) or the platform's (e.g. hidraw)
enum TSource { SourceNone, SourceVirtual, SourceRaw };

static std::mutex s_Lock;
static TSource s_Source = SourceNone;		// attached device
static bool s_bDelivered;			// attach state MDT knows
static sockaddr_in s_Sender;			// SourceVirtual
static int s_hSocket = -1;
static THostHIDWrite *s_pRawWrite;		// SourceRaw
static void *s_pRawParam;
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

// ---- the platform's real device ----

bool host_hid_raw_attach (THostHIDWrite *pWrite, void *pParam)
{
	std::lock_guard<std::mutex> Guard (s_Lock);
	if (s_Source != SourceNone)		// the virtual Jam is attached
	{
		return false;
	}

	s_Source = SourceRaw;
	s_pRawWrite = pWrite;
	s_pRawParam = pParam;
	s_Reports.clear ();

	return true;
}

void host_hid_raw_report (const uint8_t *pReport, unsigned nLength)
{
	std::lock_guard<std::mutex> Guard (s_Lock);
	if (s_Source == SourceRaw)
	{
		s_Reports.emplace_back (pReport, pReport + nLength);
	}
}

void host_hid_raw_detach (void)
{
	std::lock_guard<std::mutex> Guard (s_Lock);
	if (s_Source == SourceRaw)
	{
		s_Source = SourceNone;
		s_pRawWrite = nullptr;
	}
}

// ---- to and from MDT (sketch thread) ----

// an output report from MDT
static bool SendHandler (const uint8_t *pReport, unsigned nLength)
{
	std::lock_guard<std::mutex> Guard (s_Lock);

	if (s_Source == SourceRaw)
	{
		return (*s_pRawWrite) (pReport, nLength, s_pRawParam);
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

#ifdef MDT_MASCHINE_JAM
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
#endif
}
