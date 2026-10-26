//
// mdtjam.cpp
//
#include "mdtjam.h"
#include <circle/devicenameservice.h>
#include <circle/logger.h>
#include <circle/timer.h>
#include <circle/util.h>
#include <stdio.h>
#include <string.h>

static const char From[] = "jam";

static const unsigned ScanTicks = 200000;	// 200 ms
static const unsigned UpdateTicks = 10000;	// 10 ms, at most 100 LED updates/s

CMDTJam::CMDTJam (void)
:	m_pJam (0),
	m_hRemoved (0),
	m_nNextScan (0),
	m_nNextUpdate (0),
	m_nEvents (0),
	m_nPaletteBase (4)
{
}

void CMDTJam::Initialize (void)
{
	CNIControllerDevice::RegisterDriver ();
}

void CMDTJam::Process (void)
{
	unsigned nTicks = CTimer::Get ()->GetClockTicks ();

	if (   m_pJam == 0
	    && (int) (nTicks - m_nNextScan) >= 0)
	{
		m_nNextScan = nTicks + ScanTicks;

		for (unsigned i = 1; i <= 4; i++)
		{
			CNIControllerDevice *pDevice = static_cast<CNIControllerDevice *> (
				CDeviceNameService::Get ()->GetDevice ("nictl", i, FALSE));
			if (   pDevice != 0
			    && pDevice->GetModel () == CNIControllerDevice::ModelMaschineJam)
			{
				Attach (static_cast<CNIMaschineJam *> (pDevice));
				break;
			}
		}
	}

	CNIMaschineJam *pJam = m_pJam;
	if (pJam == 0)
	{
		return;
	}

	TNIEvent Event;
	while (pJam->GetEvent (&Event))
	{
		HandleEvent (Event);
	}

	if ((int) (nTicks - m_nNextUpdate) >= 0)
	{
		m_nNextUpdate = nTicks + UpdateTicks;
		pJam->Update ();
	}
}

boolean CMDTJam::Command (const char *pCommand, CString *pReply)
{
	if (strncmp (pCommand, "jam", 3) != 0)
	{
		return FALSE;
	}

	const char *pArgs = pCommand + 3;
	unsigned nPad, nColour;

	if (*pArgs == '\0')
	{
		pReply->Format ("jam=%s events=%u", m_pJam ? "connected" : "none", m_nEvents);
	}
	else if (m_pJam == 0)
	{
		*pReply = "no Jam";
	}
	else if (strcmp (pArgs, " test") == 0)
	{
		for (unsigned i = 0; i < CNIMaschineJam::PadCount; i++)
		{
			m_pJam->SetPad (i, i);
		}
		*pReply = "ok";
	}
	else if (strcmp (pArgs, " clear") == 0)
	{
		Clear ();
		*pReply = "ok";
	}
	else if (sscanf (pArgs, " pad %u %u", &nPad, &nColour) == 2)
	{
		m_pJam->SetPad (nPad, nColour);
		*pReply = "ok";
	}
	else
	{
		*pReply = "usage: jam [test|clear|pad <0..63> <colour>]";
	}

	return TRUE;
}

void CMDTJam::Attach (CNIMaschineJam *pJam)
{
	m_pJam = pJam;
	m_hRemoved = pJam->RegisterRemovedHandler (DeviceRemovedHandler, this);

	CLogger::Get ()->Write (From, LogNotice, "Maschine Jam attached");

	Clear ();
	ShowPalette ();
	pJam->SetLED (CNIMaschineJam::LEDShift, 0x20);
}

void CMDTJam::HandleEvent (const TNIEvent &Event)
{
	m_nEvents++;

	switch (Event.Type)
	{
	case NIEventButton:
		CLogger::Get ()->Write (From, LogDebug, "button %u %s", Event.nControl,
					Event.nValue ? "down" : "up");
		if (   Event.nControl >= CNIMaschineJam::ButtonPad1
		    && Event.nControl < CNIMaschineJam::ButtonPad1 + CNIMaschineJam::PadCount)
		{
			m_pJam->SetPad (Event.nControl - CNIMaschineJam::ButtonPad1,
					Event.nValue ? CNIMaschineJam::Colour (CNIMaschineJam::HueWhite) : 0);
		}
		else if (Event.nControl == CNIMaschineJam::ButtonShift)
		{
			m_pJam->SetLED (CNIMaschineJam::LEDShift, Event.nValue ? 0x7F : 0x20);
		}
		break;

	case NIEventEncoder:
		CLogger::Get ()->Write (From, LogDebug, "encoder %d", Event.nValue);
		m_nPaletteBase = (m_nPaletteBase + Event.nValue * 4) & 0x7F;
		ShowPalette ();
		break;

	case NIEventStrip: {
		CLogger::Get ()->Write (From, LogDebug, "strip %u %d", Event.nControl, Event.nValue);
		unsigned nLEDs = Event.nValue < 0 ? 0
			       : 1 + Event.nValue * (CNIMaschineJam::StripLEDs - 1) / CNIMaschineJam::StripMax;
		m_pJam->SetStripBar (Event.nControl, nLEDs,
				     CNIMaschineJam::Colour (CNIMaschineJam::HueCyan));
		} break;

	default:
		break;
	}
}

void CMDTJam::Clear (void)
{
	for (unsigned i = 0; i < CNIMaschineJam::PadCount; i++)
	{
		m_pJam->SetPad (i, 0);
	}

	for (unsigned i = 0; i < 8; i++)
	{
		m_pJam->SetScene (i, 0);
		m_pJam->SetGroup (i, 0);
		m_pJam->SetStripBar (i, 0, 0);
	}

	for (unsigned i = 0; i < CNIMaschineJam::LEDCount; i++)
	{
		m_pJam->SetLED (i, 0);
	}
}

// 8 colours from m_nPaletteBase on the scene buttons, the index (/ 4) on the
// group buttons as binary
void CMDTJam::ShowPalette (void)
{
	for (unsigned i = 0; i < 8; i++)
	{
		m_pJam->SetScene (i, (m_nPaletteBase + i) & 0x7F);
		m_pJam->SetGroup (i, (m_nPaletteBase >> 2) & (0x80 >> i)
				     ? CNIMaschineJam::Colour (CNIMaschineJam::HueWhite, 1) : 0);
	}
}

void CMDTJam::DeviceRemovedHandler (CDevice *pDevice, void *pContext)
{
	CMDTJam *pThis = static_cast<CMDTJam *> (pContext);

	pThis->m_pJam = 0;
	pThis->m_hRemoved = 0;

	CLogger::Get ()->Write (From, LogNotice, "Maschine Jam detached");
}
