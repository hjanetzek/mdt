//
// mdtnicontrol.cpp
//
#include "mdtnicontrol.h"
#include <circle/timer.h>
#include <circle/logger.h>
#include <circle/util.h>

typedef CMyKontrolHost MK;

static const char From[] = "mykontrol";

// MicroDexed-touch (circle_ni.cpp)
extern "C" int circle_follow_target (const char **ppName);
extern "C" int circle_default_target (const char **ppName);
extern "C" void circle_transport (int nCommand);
extern "C" int circle_is_running (void);
extern "C" int circle_is_recording (void);
extern "C" int circle_tempo (void);
extern "C" int circle_page_id (const char *pPage);
extern "C" int circle_preset_step (int nDir, const char **ppName);
extern "C" int circle_instrument_page (int nChannel, const char **ppName);

static const unsigned ModeFollow = MK::ModeInstrument;
static const unsigned ModeChannel = MK::ModeHost;

static const struct
{
	u8 ucCC;
	u8 ucInitial;
	boolean bBipolar;
	const char *pName;
}
KnobMap[8] =
{
	{7,   100, FALSE, "Volume"},
	{10,  64,  TRUE,  "Pan"},
	{91,  0,   FALSE, "Reverb"},
	{93,  0,   FALSE, "Chorus"},
	{107, 0,   FALSE, "Delay"},
	{104, 127, FALSE, "Cutoff"},
	{103, 0,   FALSE, "Resonance"},
	{1,   0,   FALSE, "Modulation"}
};

// buttons that MDT uses (lit dim)
static const u8 Mapped[] = { MK::ControlUndo, MK::ControlBrowser, MK::ControlLoop,
			     MK::ControlQuantize, MK::ControlIdeas, MK::ControlMetro,
			     MK::ControlStop, MK::ControlPresetUp, MK::ControlPresetDown };

CMDTNIControl::CMDTNIControl (CMDTInput *pInput, CMDTUSBMIDI *pUSBMIDI)
:	m_pInput (pInput),
	m_pUSBMIDI (pUSBMIDI),
	m_Host ("MicroDexed-touch", "circle"),
	m_pMIDIDevice (nullptr),
	m_nNextScan (0),
	m_nChannel (0),
	m_nOutChannel (0),
	m_TargetName ("DX1"),
	m_bHaveTarget (FALSE),
	m_FollowName ("DX1"),
	m_nFollowChannel (0),
	m_nNextTarget (0),
	m_nShownChannel (-1),
	m_bWasRunning (FALSE),
	m_bWasRecording (FALSE),
	m_nShownTempo (-1)
{
	memset (m_NoteChannel, 0, sizeof m_NoteChannel);
	for (unsigned nChannel = 0; nChannel < 16; nChannel++)
	{
		for (unsigned i = 0; i < Knobs; i++)
		{
			m_KnobValue[nChannel][i] = KnobMap[i].ucInitial;
		}
	}
}

void CMDTNIControl::Initialize (void)
{
	m_Host.SetSendHandler (SendHandler, this);
	m_pUSBMIDI->SetFilter (FilterPacket, this);
}

void CMDTNIControl::Process (void)
{
	unsigned nTicks = CTimer::Get ()->GetClockTicks ();

	if ((int) (nTicks - m_nNextScan) >= 0)
	{
		m_nNextScan = nTicks + 200000;
		CDevice *pDevice = m_pUSBMIDI->FindMIDIDevice ("My Kontrol");
		if (pDevice != m_pMIDIDevice)
		{
			m_Host.Reset ();
			m_pMIDIDevice = pDevice;
			CLogger::Get ()->Write (From, LogNotice, "Keyboard %s",
						pDevice ? "attached" : "detached");
		}
	}

	if (m_pMIDIDevice == nullptr)
	{
		return;
	}

	m_Host.Process ();

	TMyKontrolEvent Event;
	while (m_Host.GetEvent (&Event))
	{
		switch (Event.Type)
		{
		case MKEventConnected:
		case MKEventRefresh:
			SendFullState ();
			break;

		case MKEventView:
			UpdateTarget ();
			SendPage ();
			break;

		case MKEventButton:
			if (Event.nValue)
			{
				HandleButton (Event.nControl);
			}
			break;

		case MKEventKnob:
			HandleKnob (Event.nControl, Event.nValue);
			break;

		case MKEventEncoder: {
			CString Command;
			Command.Format ("enc %c %d", m_Host.IsShift () ? 'l' : 'r', Event.nValue);
			Inject (Command);
			} break;

		default:
			break;
		}
	}

	if (!m_Host.IsConnected ())
	{
		return;
	}

	if ((int) (nTicks - m_nNextTarget) >= 0)
	{
		m_nNextTarget = nTicks + 50000;
		UpdateTarget ();
		if (   m_nOutChannel != m_nShownChannel
		    || m_TargetName.Compare (m_ShownName) != 0)
		{
			SendPage ();
		}
	}

	boolean bRunning = circle_is_running () != 0;
	boolean bRecording = circle_is_recording () != 0;
	int nTempo = circle_tempo ();
	if (   bRunning != m_bWasRunning
	    || bRecording != m_bWasRecording
	    || nTempo != m_nShownTempo)
	{
		m_bWasRunning = bRunning;
		m_bWasRecording = bRecording;
		m_nShownTempo = nTempo;
		m_Host.SendTransport (bRunning, bRecording, nTempo * 10);
		SendLights ();
	}
}

void CMDTNIControl::GetStatus (CString *pStatus) const
{
	pStatus->Format ("mykontrol %s mode=%u out=%u target=%s",
			 m_pMIDIDevice == nullptr ? "none"
			 : (m_Host.IsConnected () ? "connected" : "attached"),
			 m_Host.GetMode (), m_nOutChannel + 1, (const char *) m_TargetName);
}

boolean CMDTNIControl::IsFollow (void) const
{
	return m_Host.GetMode () != ModeChannel;
}

void CMDTNIControl::SendFullState (void)
{
	static const u8 IDs[] = {ModeFollow, ModeChannel};
	static const u8 Flags[] = {1, 1};
	static const char *const Names[] = {"Instrument", "Channel"};
	m_Host.SendModes (2, IDs, Flags, Names);	// answered by VIEW -> SendPage()

	UpdateTarget ();
	SendPage ();

	m_bWasRunning = circle_is_running () != 0;
	m_bWasRecording = circle_is_recording () != 0;
	m_nShownTempo = circle_tempo ();
	m_Host.SendTransport (m_bWasRunning, m_bWasRecording, m_nShownTempo * 10);
	SendLights ();
}

void CMDTNIControl::SendPage (void)
{
	CString Subtitle;
	Subtitle.Format ("MIDI channel %u", m_nOutChannel + 1);
	m_Host.SendPage (m_Host.GetMode (), m_TargetName, Subtitle);

	for (unsigned i = 0; i < Knobs; i++)
	{
		m_Host.SendSlot (i, MK::SlotContinuous, KnobMap[i].pName, KnobMap[i].bBipolar);
		SendKnobValue (i);
	}

	m_nShownChannel = m_nOutChannel;
	m_ShownName = m_TargetName;
}

void CMDTNIControl::SendKnobValue (unsigned nKnob)
{
	unsigned nValue = m_KnobValue[m_nOutChannel][nKnob];
	CString Text;
	if (KnobMap[nKnob].bBipolar)
	{
		Text.Format ("%d", (int) nValue - 64);
	}
	else
	{
		Text.Format ("%u", nValue);
	}

	m_Host.SendValue (nKnob, nValue * 16383 / 127, Text);
}

void CMDTNIControl::SendLights (void)
{
	for (u8 ucControl : Mapped)
	{
		m_Host.SendLight (ucControl, MK::LightDim);
	}

	m_Host.SendLight (MK::ControlPlay, m_bWasRunning ? MK::LightOn : MK::LightDim);
	m_Host.SendLight (MK::ControlRec, m_bWasRecording ? MK::LightOn : MK::LightDim);
}

void CMDTNIControl::HandleButton (unsigned nControl)
{
	switch (nControl)
	{
	case MK::ControlPlay:	circle_transport (0);		break;
	case MK::ControlStop:	circle_transport (1);		break;

	case MK::ControlUndo:		Inject ("s 1");		break;	// main menu
	case MK::ControlBrowser: {	// the page of the instrument on the routed channel
		const char *pName = "no instrument";
		int nID = circle_instrument_page (m_nOutChannel + 1, &pName);
		if (nID >= 0)
		{
			CMDTInput::PostShortcut (1000 + nID);
		}				// -2: the page is open and was redrawn
		CString Channel;
		Channel.Format ("Channel %u", m_nOutChannel + 1);
		m_Host.SendNotify (Channel, pName);
		} break;
	case MK::ControlLoop:		Inject ("s 3");		break;	// pattern editor
	case MK::ControlQuantize:	Inject ("s 4");		break;	// song

	case MK::ControlIdeas:	JumpToPage ("livesequencer");	break;
	case MK::ControlMetro:	JumpToPage ("mixer");		break;
	case MK::ControlRec:	JumpToPage ("arp");		break;
	case MK::ControlMute:	JumpToPage ("mutematrix");	break;	// Shift + M

	case MK::ControlPresetUp:
	case MK::ControlPresetDown:
		if (!IsFollow ())
		{
			int nStep = nControl == MK::ControlPresetUp ? 1 : 15;
			m_nChannel = (m_nChannel + nStep) % 16;
			UpdateTarget ();
			SendPage ();
		}
		else
		{
			const char *pName;
			if (circle_preset_step (nControl == MK::ControlPresetUp ? -1 : 1, &pName))
			{
				m_Host.SendNotify (m_TargetName, pName);
			}
		}
		break;

	case MK::Control4DPush:		Inject ("push r");	break;
	case MK::Control4DLeft:		Inject ("push l");	break;	// back
	case MK::Control4DRight:	Inject ("push r");	break;
	case MK::Control4DUp:		Inject ("enc l 1");	break;
	case MK::Control4DDown:		Inject ("enc l -1");	break;

	default:
		break;
	}
}

void CMDTNIControl::HandleKnob (unsigned nKnob, int nSteps)
{
	if (nKnob >= Knobs)
	{
		return;
	}

	unsigned nChannel = m_nOutChannel;
	int nValue = m_KnobValue[nChannel][nKnob] + nSteps;
	nValue = nValue < 0 ? 0 : (nValue > 127 ? 127 : nValue);
	if (nValue == m_KnobValue[nChannel][nKnob])
	{
		return;
	}

	m_KnobValue[nChannel][nKnob] = nValue;
	SendCC (nChannel, KnobMap[nKnob].ucCC, nValue);
	SendKnobValue (nKnob);
}

// a CC to MDT, as if it came from the keyboard's Keys cable
void CMDTNIControl::SendCC (unsigned nChannel, unsigned nCC, unsigned nValue)
{
	const u8 Packet[4] = {0x0B, (u8) (0xB0 | nChannel), (u8) nCC, (u8) nValue};
	m_pUSBMIDI->InjectPacket (m_pMIDIDevice, Packet);
}

void CMDTNIControl::UpdateTarget (void)
{
	if (!IsFollow ())
	{
		m_nOutChannel = m_nChannel;
		m_TargetName.Format ("Channel %u", m_nChannel + 1);

		return;
	}

	const char *pName = nullptr;
	int nChannel = circle_follow_target (&pName);
	if (nChannel < 0)
	{
		if (m_bHaveTarget)
		{
			// the page edits no instrument: keep the instrument followed
			// last (also after the Channel view)
			m_TargetName = m_FollowName;
			m_nOutChannel = m_nFollowChannel;

			return;
		}

		nChannel = circle_default_target (&pName);	// none yet: DX1 (its channel
								// may still be loaded)
	}
	else
	{
		m_bHaveTarget = TRUE;
	}

	if (nChannel >= 1 && nChannel <= 16)
	{
		m_nOutChannel = nChannel - 1;
		m_TargetName = pName;
	}
	else if (nChannel == 0)		// omni
	{
		m_nOutChannel = 0;
		m_TargetName.Format ("%s (omni)", pName);
	}
	else
	{
		m_TargetName.Format ("%s (off)", pName);
	}

	m_FollowName = m_TargetName;
	m_nFollowChannel = m_nOutChannel;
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

boolean CMDTNIControl::SendHandler (const u8 *pPackets, unsigned nLength, void *pParam)
{
	CMDTNIControl *pThis = static_cast<CMDTNIControl *> (pParam);

	return    pThis->m_pMIDIDevice != nullptr
	       && pThis->m_pUSBMIDI->SendPackets (pThis->m_pMIDIDevice, pPackets, nLength);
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
	if ((pPacket[0] >> 4) == 1)		// DAW cable: the protocol
	{
		m_Host.ReceivePacket (pPacket);

		return FALSE;
	}

	u8 ucStatus = pPacket[1] & 0xF0;
	if (ucStatus < 0x80 || ucStatus > 0xE0)
	{
		return TRUE;
	}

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

	default:
		break;
	}

	pPacket[1] = ucStatus | nChannel;

	return TRUE;
}
