//
// mdtnicontrol.cpp
//
#include "mdtnicontrol.h"
#include "nativefont.h"
#include <circle/devicenameservice.h>
#include <circle/timer.h>
#include <circle/logger.h>
#include <circle/synchronize.h>
#include <circle/util.h>
#include <assert.h>

typedef CNIKompleteKontrolM32 M32;

static const char From[] = "nictl";

// MicroDexed-touch (circle_ni.cpp)
extern "C" int circle_follow_target (const char **ppName);
extern "C" void circle_transport (int nCommand);
extern "C" int circle_is_running (void);
extern "C" int circle_page_id (const char *pPage);

static const struct
{
	u8 ucCC;
	u8 ucInitial;
	const char *pName;
}
KnobMap[M32::KnobCount] =
{
	{7,   100, "VOLUME"},
	{10,  64,  "PAN"},
	{91,  0,   "REVERB"},
	{93,  0,   "CHORUS"},
	{107, 0,   "DELAY"},
	{104, 127, "CUTOFF"},
	{103, 0,   "RESONANCE"},
	{1,   0,   "MOD"}
};

CMDTNIControl::CMDTNIControl (CMDTInput *pInput, CMDTUSBMIDI *pUSBMIDI)
:	m_pInput (pInput),
	m_pUSBMIDI (pUSBMIDI),
	m_pDevice (nullptr),
	m_pMIDIDevice (nullptr),
	m_hRemoved (0),
	m_nNextScan (0),
	m_bShift (FALSE),
	m_bFollow (TRUE),
	m_nChannel (0),
	m_nOutChannel (0),
	m_TargetName ("DX1"),
	m_nNextTarget (0),
	m_nKnobRecentre (0),
	m_nLastKnob (-1),
	m_nShownKnob (-1),
	m_nShownValue (-1),
	m_bWasRunning (FALSE)
{
	memset (m_NoteChannel, 0, sizeof m_NoteChannel);
	for (unsigned i = 0; i < Knobs; i++)
	{
		m_KnobRaw[i] = 64;
		for (unsigned nChannel = 0; nChannel < 16; nChannel++)
		{
			m_KnobValue[nChannel][i] = KnobMap[i].ucInitial;
		}
	}
}

void CMDTNIControl::Initialize (void)
{
	CNIControllerDevice::RegisterDriver ();
	m_pUSBMIDI->SetFilter (FilterPacket, this);
}

void CMDTNIControl::Process (void)
{
	unsigned nTicks = CTimer::Get ()->GetClockTicks ();

	if (   m_pDevice == nullptr
	    && (int) (nTicks - m_nNextScan) >= 0)
	{
		m_nNextScan = nTicks + 200000;
		M32 *pDevice = (M32 *) CDeviceNameService::Get ()->GetDevice ("nictl1", FALSE);
		if (   pDevice != nullptr
		    && m_pUSBMIDI->FindMIDIDevice (pDevice) != nullptr)	// may come later
		{
			Connect (pDevice);
		}
	}

	M32 *pDevice = m_pDevice;
	if (pDevice == nullptr)
	{
		return;
	}

	TNIEvent Event;
	while (pDevice->GetEvent (&Event))
	{
		if (Event.Type == NIEventButton)
		{
			HandleButton (Event.nControl, Event.nValue != 0);
		}
		else if (Event.Type == NIEventEncoder)
		{
			HandleJoy (Event.nValue);
		}
	}

	// knobs out of the middle range: set the M32's value back to 64
	u32 nRecentre = __atomic_exchange_n (&m_nKnobRecentre, 0, __ATOMIC_ACQ_REL);
	for (unsigned i = 0; nRecentre != 0; i++, nRecentre >>= 1)
	{
		if (nRecentre & 1)
		{
			m_KnobRaw[i] = 64;
			DataMemBarrier ();
			const u8 Packet[4] = {0x0B, 0xB0, (u8) (M32::KnobCC + i), 64};
			m_pUSBMIDI->SendPackets (m_pMIDIDevice, Packet, sizeof Packet);
		}
	}

	if ((int) (nTicks - m_nNextTarget) >= 0)
	{
		m_nNextTarget = nTicks + 50000;
		UpdateTarget ();
	}

	UpdateFeedback ();
	pDevice->Update ();
}

void CMDTNIControl::GetStatus (CString *pStatus) const
{
	pStatus->Format ("nictl %s mode=%s out=%u target=%s",
			 m_pDevice ? "connected" : "none", m_bFollow ? "follow" : "channel",
			 m_nOutChannel + 1, (const char *) m_TargetName);
}

void CMDTNIControl::Connect (M32 *pDevice)
{
	m_pMIDIDevice = m_pUSBMIDI->FindMIDIDevice (pDevice);
	m_hRemoved = pDevice->RegisterRemovedHandler (DeviceRemovedHandler, this);
	m_Line[0] = "";
	m_Line[1] = "";
	m_nShownKnob = -2;
	DataMemBarrier ();
	m_pDevice = pDevice;

	// knobs to the middle, so they turn both ways
	m_nKnobRecentre = (1 << Knobs) - 1;

	CLogger::Get ()->Write (From, LogNotice, "M32 connected");
}

void CMDTNIControl::DeviceRemovedHandler (CDevice *pDevice, void *pContext)
{
	CMDTNIControl *pThis = static_cast<CMDTNIControl *> (pContext);

	pThis->m_pDevice = nullptr;
	pThis->m_pMIDIDevice = nullptr;

	CLogger::Get ()->Write (From, LogNotice, "M32 disconnected");
}

void CMDTNIControl::HandleButton (unsigned nButton, boolean bPressed)
{
	if (nButton == M32::ButtonShift)
	{
		m_bShift = bPressed;

		return;
	}

	if (!bPressed)
	{
		return;
	}

	switch (nButton)
	{
	case M32::ButtonPlugin:
		m_bFollow = !m_bShift;
		if (!m_bFollow)
		{
			m_nChannel = m_nOutChannel;
		}
		UpdateTarget ();
		break;

	case M32::ButtonLeft:
	case M32::ButtonRight:
		if (m_bFollow)
		{
			m_bFollow = FALSE;
			m_nChannel = m_nOutChannel;
		}
		else if (nButton == M32::ButtonLeft)
		{
			m_nChannel = (m_nChannel + 15) % 16;
		}
		else
		{
			m_nChannel = (m_nChannel + 1) % 16;
		}
		UpdateTarget ();
		break;

	case M32::ButtonPlay:	circle_transport (0);		break;
	case M32::ButtonStop:	circle_transport (1);		break;

	case M32::ButtonUndo:	Inject ("s 1");			break;	// main menu
	case M32::ButtonBrowser: Inject ("s 2");		break;	// voice select
	case M32::ButtonScale:	Inject ("s 3");			break;	// pattern editor
	case M32::ButtonQuantize: Inject ("s 4");		break;	// song

	case M32::ButtonArp:	JumpToPage ("arp");		break;
	case M32::ButtonIdeas:	JumpToPage ("livesequencer");	break;
	case M32::ButtonTrack:	JumpToPage (m_bShift ? "mutematrix" : "mixer"); break;

	case M32::ButtonPresetUp:	Inject ("enc r -1");	break;
	case M32::ButtonPresetDown:	Inject ("enc r 1");	break;

	case M32::ButtonJoyClick:	Inject ("push r");	break;
	case M32::ButtonJoyLeft:	Inject ("push l");	break;	// back
	case M32::ButtonJoyRight:	Inject ("push r");	break;
	case M32::ButtonJoyUp:		Inject ("enc l 1");	break;
	case M32::ButtonJoyDown:	Inject ("enc l -1");	break;

	default:
		break;
	}
}

void CMDTNIControl::HandleJoy (int nSteps)
{
	CString Command;
	Command.Format ("enc %c %d", m_bShift ? 'l' : 'r', nSteps);
	Inject (Command);
}

void CMDTNIControl::Inject (const char *pCommand)
{
	if (!m_pInput->Inject (pCommand))
	{
		CLogger::Get ()->Write (From, LogWarning, "Cannot inject \"%s\"", pCommand);
	}
}

void CMDTNIControl::JumpToPage (const char *pPage)
{
	int nID = circle_page_id (pPage);
	if (nID >= 0)
	{
		CMDTInput::PostShortcut (1000 + nID);
	}
}

void CMDTNIControl::UpdateTarget (void)
{
	if (!m_bFollow)
	{
		m_nOutChannel = m_nChannel;
		m_TargetName.Format ("CH %u", m_nChannel + 1);

		return;
	}

	const char *pName = nullptr;
	int nChannel = circle_follow_target (&pName);
	if (nChannel < 0)
	{
		return;			// the page edits no instrument: keep the target
	}

	if (nChannel >= 1 && nChannel <= 16)
	{
		m_nOutChannel = nChannel - 1;
		m_TargetName.Format ("%s CH%d", pName, nChannel);
	}
	else if (nChannel == 0)		// omni
	{
		m_nOutChannel = 0;
		m_TargetName.Format ("%s OMNI", pName);
	}
	else
	{
		m_TargetName.Format ("%s OFF", pName);
	}
}

void CMDTNIControl::UpdateFeedback (void)
{
	M32 *pDevice = m_pDevice;

	// LEDs: mode, sequencer; buttons with a function dimly lit
	static const u8 Lit[] = { M32::LEDUndo, M32::LEDBrowser, M32::LEDScale, M32::LEDQuantize,
				  M32::LEDArp, M32::LEDIdeas, M32::LEDTrack, M32::LEDStop,
				  M32::LEDLeft, M32::LEDRight, M32::LEDPresetUp, M32::LEDPresetDown };
	for (u8 ucLED : Lit)
	{
		pDevice->SetLED (ucLED, 0x10);
	}
	boolean bRunning = circle_is_running () != 0;
	pDevice->SetLED (M32::LEDPlay, bRunning ? 0x7F : 0x10);
	pDevice->SetLED (M32::LEDPlugin, m_bFollow ? 0x7F : 0x10);
	pDevice->SetLED (M32::LEDShift, m_bShift ? 0x7F : 0);

	// OLED: line 1 routing, line 2 the last knob
	CString Line;
	Line.Format ("%s %s", m_bFollow ? "FOLLOW" : "MIDI", (const char *) m_TargetName);
	if (strcmp (Line, m_Line[0]) != 0)
	{
		m_Line[0] = Line;
		DrawText (0, Line);
	}

	int nKnob = m_nLastKnob;
	int nValue = nKnob >= 0 ? m_KnobValue[m_nOutChannel][nKnob] : -1;
	if (   nKnob != m_nShownKnob
	    || nValue != m_nShownValue)
	{
		m_nShownKnob = nKnob;
		m_nShownValue = nValue;
		if (nKnob >= 0)
		{
			Line.Format ("%s %d", KnobMap[nKnob].pName, nValue);
		}
		else
		{
			Line = "MicroDexed";
		}
		DrawText (1, Line);
	}
}

// a line of up to 14 characters, NativeFont1 (9 x 11)
void CMDTNIControl::DrawText (unsigned nLine, const char *pText)
{
	M32 *pDevice = m_pDevice;
	const TNativeFont &Font = NativeFont1;
	unsigned y0 = 2 + nLine * 16;

	for (unsigned y = nLine * 16; y < nLine * 16 + 16; y++)
	{
		for (unsigned x = 0; x < pDevice->GetDisplayWidth (); x++)
		{
			pDevice->SetPixel (x, y, FALSE);
		}
	}

	for (unsigned x0 = 1; *pText && x0 + Font.nWidth <= pDevice->GetDisplayWidth ();
	     pText++, x0 += Font.nWidth)
	{
		const uint32_t *pRows = Font.Glyph (*pText);
		if (pRows == nullptr)
		{
			continue;
		}

		for (unsigned y = 0; y < Font.nHeight; y++)
		{
			for (unsigned x = 0; x < Font.nWidth; x++)
			{
				if (pRows[y] & (1 << (Font.nWidth - 1 - x)))
				{
					pDevice->SetPixel (x0 + x, y0 + y, TRUE);
				}
			}
		}
	}
}

boolean CMDTNIControl::FilterPacket (CDevice *pMIDIDevice, u8 *pPacket, void *pParam)
{
	CMDTNIControl *pThis = static_cast<CMDTNIControl *> (pParam);

	if (   pMIDIDevice == nullptr
	    || pMIDIDevice != pThis->m_pMIDIDevice)
	{
		return TRUE;
	}

	return pThis->Filter (pPacket);
}

// pPacket: USB MIDI event packet (header, status, data 1, data 2); FALSE drops it
boolean CMDTNIControl::Filter (u8 *pPacket)
{
	u8 ucStatus = pPacket[1] & 0xF0;
	unsigned nChannel = m_nOutChannel;

	switch (ucStatus)
	{
	case 0x90:
	case 0x80:
		if (ucStatus == 0x90 && pPacket[3] != 0)
		{
			m_NoteChannel[pPacket[2] & 0x7F] = nChannel;
		}
		else
		{
			nChannel = m_NoteChannel[pPacket[2] & 0x7F];
		}
		break;

	case 0xA0:
		nChannel = m_NoteChannel[pPacket[2] & 0x7F];
		break;

	case 0xB0: {
		unsigned nKnob = pPacket[2] - M32::KnobCC;
		if (nKnob >= Knobs)
		{
			break;			// e.g. CC 1 of the mod strip
		}

		int nDelta = (int) pPacket[3] - m_KnobRaw[nKnob];
		m_KnobRaw[nKnob] = pPacket[3];
		if (pPacket[3] < 32 || pPacket[3] > 96)
		{
			__atomic_or_fetch (&m_nKnobRecentre, 1 << nKnob, __ATOMIC_RELEASE);
		}

		int nValue = m_KnobValue[nChannel][nKnob] + nDelta;
		nValue = nValue < 0 ? 0 : (nValue > 127 ? 127 : nValue);
		m_KnobValue[nChannel][nKnob] = nValue;
		m_nLastKnob = nKnob;

		pPacket[2] = KnobMap[nKnob].ucCC;
		pPacket[3] = nValue;
		} break;

	default:
		break;
	}

	if (ucStatus >= 0x80 && ucStatus <= 0xE0)
	{
		pPacket[1] = ucStatus | nChannel;
	}

	return TRUE;
}
