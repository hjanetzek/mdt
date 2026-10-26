//
// hostcontrol.cpp
//
#include "hostcontrol.h"
#include "hostwindow.h"
#include "hostmidi.h"
#include "ili9341emu.h"
#include <Audio.h>
#include <circle/logger.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

LOGMODULE ("control");

CHostControl::CHostControl (CMDTInput *pInput, CHostAudio *pAudio, CMDTNIControl *pNIControl)
:	m_pInput (pInput),
	m_pAudio (pAudio),
	m_pNIControl (pNIControl),
	m_hSocket (-1)
{
}

CHostControl::~CHostControl (void)
{
	if (m_hSocket >= 0)
	{
		close (m_hSocket);
	}
}

bool CHostControl::Initialize (unsigned nPort)
{
	m_hSocket = socket (AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0);
	if (m_hSocket < 0)
	{
		return false;
	}

	sockaddr_in Address = {};
	Address.sin_family = AF_INET;
	Address.sin_port = htons (nPort);
	Address.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
	if (bind (m_hSocket, (sockaddr *) &Address, sizeof Address) < 0)
	{
		LOGERR ("Cannot bind to UDP port %u", nPort);
		close (m_hSocket);
		m_hSocket = -1;

		return false;
	}

	LOGNOTE ("Control port 127.0.0.1:%u", nPort);

	return true;
}

void CHostControl::Poll (void)
{
	if (m_hSocket < 0)
	{
		return;
	}

	while (true)
	{
		char Buffer[1500];
		sockaddr_in Sender;
		socklen_t nSenderLength = sizeof Sender;
		ssize_t nLength = recvfrom (m_hSocket, Buffer, sizeof Buffer - 1, 0,
					    (sockaddr *) &Sender, &nSenderLength);
		if (nLength <= 0)
		{
			return;
		}

		Buffer[nLength] = '\0';
		while (nLength > 0 && (Buffer[nLength-1] == '\n' || Buffer[nLength-1] == '\r'))
		{
			Buffer[--nLength] = '\0';
		}

		std::string Reply;
		if (strcmp (Buffer, "screenshot") == 0)
		{
			SendScreenshot (&Sender);
			Reply = "ok";
		}
		else if (strncmp (Buffer, "vmidi ", 6) == 0)
		{
			host_vmidi_command (Buffer + 6, Sender, m_hSocket, &Reply);
		}
		else
		{
			HandleCommand (Buffer, &Reply);
		}

		sendto (m_hSocket, Reply.data (), Reply.size (), 0, (sockaddr *) &Sender, nSenderLength);

		if (strcmp (Buffer, "quit") == 0)
		{
			LOGNOTE ("quit");
			_exit (0);
		}
	}
}

void CHostControl::HandleCommand (const char *pCommand, std::string *pReply)
{
	char Text[512];

	if (strcmp (pCommand, "ping") == 0)
	{
		*pReply = "pong";
	}
	else if (strcmp (pCommand, "uptime") == 0)
	{
		snprintf (Text, sizeof Text, "%lu", (unsigned long) (millis () / 1000));
		*pReply = Text;
	}
	else if (strcmp (pCommand, "quit") == 0)
	{
		*pReply = "bye";	// Poll() exits after the reply
	}
	else if (strncmp (pCommand, "inject ", 7) == 0)
	{
		unsigned x, y, nMs = 150;
		if (sscanf (pCommand + 7, "touch %u %u %u", &x, &y, &nMs) >= 2)
		{
			CHostWindow::InjectTouch (x, y, nMs);
			*pReply = "ok";
		}
		else
		{
			*pReply = m_pInput->Inject (pCommand + 7) ? "ok" : "error";
		}
	}
	else if (strcmp (pCommand, "inputs") == 0)
	{
		snprintf (Text, sizeof Text, "0x%04X", m_pInput->GetState ());
		*pReply = Text;
	}
	else if (strcmp (pCommand, "touch") == 0)
	{
		int x, y;
		*pReply = circle_touch_read (&x, &y) ? (snprintf (Text, sizeof Text, "touched x=%d y=%d", x, y), Text)
						      : "released";
	}
	else if (strcmp (pCommand, "midi") == 0)
	{
		host_midi_status (pReply);
	}
	else if (strcmp (pCommand, "mykontrol") == 0)
	{
		CString Status;
		m_pNIControl->GetStatus (&Status);
		*pReply = (const char *) Status;
	}
	else if (strcmp (pCommand, "mdtstats") == 0)
	{
		snprintf (Text, sizeof Text, "blocks=%u underruns=%u cpu=%.1f cpumax=%.1f mem=%u memmax=%u",
			  m_pAudio->GetBlocks (), m_pAudio->GetUnderruns (),
			  AudioProcessorUsage (), AudioProcessorUsageMax (),
			  AudioMemoryUsage (), AudioMemoryUsageMax ());
		*pReply = Text;
	}
	else
	{
		snprintf (Text, sizeof Text, "error: unknown command \"%s\"", pCommand);
		*pReply = Text;
	}
}

// packets of { u32 first pixel, u32 total pixels, u32 width, u32 height,
// u16 RGB565[] }, as kernel.cpp sends them
void CHostControl::SendScreenshot (const void *pSenderAddress)
{
	sockaddr_in Target = *(const sockaddr_in *) pSenderAddress;
	Target.sin_port = htons (5002);

	CILI9341Emulator *pEmulator = CILI9341Emulator::Get ();
	const unsigned nWidth = CILI9341Emulator::NativeWidth;
	const unsigned nHeight = CILI9341Emulator::NativeHeight;
	const unsigned nTotal = nWidth * nHeight;

	uint16_t *pImage = new uint16_t[nTotal];
	for (unsigned y = 0; y < nHeight; y++)
	{
		memcpy (pImage + y * nWidth, pEmulator->GetNativeRow (y), nWidth * 2);
	}

	const unsigned PixelsPerPacket = 640;
	uint8_t Packet[16 + PixelsPerPacket * 2];
	for (unsigned nPixel = 0, nSeq = 0; nPixel < nTotal; nPixel += PixelsPerPacket, nSeq++)
	{
		unsigned nCount = nTotal - nPixel < PixelsPerPacket ? nTotal - nPixel : PixelsPerPacket;

		uint32_t Header[4] = {nPixel, nTotal, nWidth, nHeight};
		memcpy (Packet, Header, sizeof Header);
		memcpy (Packet + 16, pImage + nPixel, nCount * 2);

		sendto (m_hSocket, Packet, 16 + nCount * 2, 0, (sockaddr *) &Target, sizeof Target);

		if (nSeq % 32 == 31)
		{
			usleep (200);
		}
	}

	delete [] pImage;
}
