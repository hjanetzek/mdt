//
// mdtinput.cpp
//
#include "mdtinput.h"
#if __has_include("virtual_input.h")
#include "virtual_input.h"
#define MDT_VIRTUAL_INPUT
#endif
#include <TeensyTimerTool.h>
#include <circle/logger.h>
#include <circle/util.h>
#include <stdio.h>
#include <stdlib.h>

static const char From[] = "mdtinput";

volatile int CMDTInput::s_nShortcut = 0;
CMDTInput *CMDTInput::s_pThis = nullptr;

static const unsigned PressPolls = 5;		// 5 ms low: pressed
static const unsigned ReleasePolls = 30;	// 30 ms high: released

CMDTInput::CMDTInput (CZynMCP23017 *pMCP)
:	m_pMCP (pMCP),
	m_usState (0xFFFF),
	m_bValid (FALSE),
	m_nReadErrors (0),
	m_Pins {
		// MicroDexed-touch config.h: ENC_L_PIN_A 32, ENC_L_PIN_B 31, BUT_L_PIN 30
		// (A and B crossed: MDT expects the other turning direction)
		{ 32, CZynMCP23017::Encoders[1].nB, nullptr },
		{ 31, CZynMCP23017::Encoders[1].nA, nullptr },
		{ 30, CZynMCP23017::Encoders[1].nSwitch, nullptr },
		// ENC_R_PIN_A 28, ENC_R_PIN_B 29, BUT_R_PIN 25
		{ 28, CZynMCP23017::Encoders[3].nB, nullptr },
		{ 29, CZynMCP23017::Encoders[3].nA, nullptr },
		{ 25, CZynMCP23017::Encoders[3].nSwitch, nullptr }
	},
	m_nFrameHead (0),
	m_nFrameTail (0),
	m_nFramePollsLeft (0),
	m_EncInject {{0, FALSE, 0, 0}, {0, FALSE, 0, 0}},
	m_nLowCount {0, 0, 0, 0},
	m_nHighCount {ReleasePolls, ReleasePolls, ReleasePolls, ReleasePolls}
{
	s_pThis = this;
}

boolean CMDTInput::Initialize (void)
{
	if (!m_pMCP->Initialize ())
	{
		return FALSE;
	}

	u16 usState;
	if (m_pMCP->Read (&usState))
	{
		m_usState = usState;
		m_bValid = TRUE;
	}

	static const TArduinoPinHandler Handler =
	{
		PinMode, DigitalWrite, DigitalRead, nullptr, nullptr, AttachInterrupt
	};
	arduino_set_pin_handler (&Handler);

	arduino_timer_set_poll (Poll, this, 1000);

	return TRUE;
}

void CMDTInput::Poll (void *pParam)
{
	static_cast<CMDTInput *> (pParam)->Update ();
}

void CMDTInput::Update (void)
{
	u16 usState;
	if (!m_pMCP->Read (&usState))
	{
		m_nReadErrors++;

		return;
	}

	// injected input overrides the hardware
	unsigned nTail = m_nFrameTail;
	if (nTail != __atomic_load_n (&m_nFrameHead, __ATOMIC_ACQUIRE))
	{
		const TFrame *pFrame = &m_Frames[nTail % FrameQueueSize];
		if (m_nFramePollsLeft == 0)
		{
			m_nFramePollsLeft = pFrame->usPolls;
		}

		usState &= ~pFrame->usLowMask;

		if (--m_nFramePollsLeft == 0)
		{
			__atomic_store_n (&m_nFrameTail, nTail + 1, __ATOMIC_RELEASE);
		}
	}

	UpdateEncoderInject (0, CZynMCP23017::Encoders[1], &usState);
	UpdateEncoderInject (1, CZynMCP23017::Encoders[3], &usState);

	u16 usChanged = usState ^ m_usState;
	m_usState = usState;
	m_bValid = TRUE;

	// encoder and button pins: call each attached handler once
	void (*Called[NumPins]) (void);
	unsigned nCalled = 0;
	for (unsigned i = 0; i < NumPins; i++)
	{
		void (*pHandler) (void) = m_Pins[i].pHandler;
		if (   !pHandler
		    || !(usChanged & (1 << m_Pins[i].nBit)))
		{
			continue;
		}

		boolean bDone = FALSE;
		for (unsigned j = 0; j < nCalled; j++)
		{
			bDone |= Called[j] == pHandler;
		}

		if (!bDone)
		{
			Called[nCalled++] = pHandler;

			audio_lock_set (AUDIO_LOCK_ISR);	// like a Teensy ISR
			(*pHandler) ();
			audio_lock_clear (AUDIO_LOCK_ISR);
		}
	}

	// S1..S4
	for (unsigned i = 0; i < 4; i++)
	{
		if (usState & (1 << CZynMCP23017::Switches[i]))
		{
			m_nLowCount[i] = 0;
			if (m_nHighCount[i] < ReleasePolls)
			{
				m_nHighCount[i]++;
			}
		}
		else if (m_nHighCount[i] >= ReleasePolls)
		{
			if (++m_nLowCount[i] >= PressPolls)
			{
				m_nHighCount[i] = 0;	// wait for the release
				__atomic_store_n (&s_nShortcut, (int) i + 1, __ATOMIC_RELEASE);
			}
		}
	}
}

void CMDTInput::PostShortcut (int nShortcut)
{
	__atomic_store_n (&s_nShortcut, nShortcut, __ATOMIC_RELEASE);
}

int CMDTInput::TakeShortcut (void)
{
	return __atomic_exchange_n (&s_nShortcut, 0, __ATOMIC_ACQUIRE);
}

#ifndef MDT_VIRTUAL_INPUT
// MDT without virtual input (virtual_input.h): its Circle hook in
// lcdml_menu_control() takes the shortcut (UI.cpp, circle_take_shortcut())
extern "C" int circle_take_shortcut (void)
{
	return CMDTInput::TakeShortcut ();
}
#endif

// s_nShortcut: 1..4 = S1..S4 (input polling), 1000 + LCDML menu id ("goto")
void CMDTInput::DeliverShortcut (void)
{
#ifdef MDT_VIRTUAL_INPUT
	int nShortcut = TakeShortcut ();
	if (nShortcut >= 1000)
	{
		virtual_input_jump_id (nShortcut - 1000);
	}
	else if (nShortcut > 0)
	{
		virtual_input_shortcut (nShortcut);
	}
#endif
}

int CMDTInput::FindPin (uint8_t ucPin) const
{
	for (unsigned i = 0; i < NumPins; i++)
	{
		if (m_Pins[i].ucTeensyPin == ucPin)
		{
			return i;
		}
	}

	return -1;
}

uint8_t CMDTInput::DigitalRead (uint8_t pin)
{
	int i = s_pThis->FindPin (pin);
	if (i < 0)
	{
		return HIGH;		// unconnected, pull-up
	}

	return (s_pThis->m_usState >> s_pThis->m_Pins[i].nBit) & 1 ? HIGH : LOW;
}

void CMDTInput::AttachInterrupt (uint8_t pin, void (*function) (void), int mode)
{
	int i = s_pThis->FindPin (pin);
	if (i < 0)
	{
		CLogger::Get ()->Write (From, LogDebug, "attachInterrupt(%u) ignored", pin);

		return;
	}

	s_pThis->m_Pins[i].pHandler = function;
}

boolean CMDTInput::AddFrame (u16 usLowMask, unsigned nPolls)
{
	unsigned nHead = m_nFrameHead;
	if (nHead - __atomic_load_n (&m_nFrameTail, __ATOMIC_ACQUIRE) >= FrameQueueSize)
	{
		return FALSE;
	}

	m_Frames[nHead % FrameQueueSize] = { usLowMask, (u16) nPolls };
	__atomic_store_n (&m_nFrameHead, nHead + 1, __ATOMIC_RELEASE);

	return TRUE;
}

boolean CMDTInput::Inject (const char *pCommand)
{
	char Kind[8] = "", Side[8] = "", Arg[8] = "";
	if (sscanf (pCommand, "%7s %7s %7s", Kind, Side, Arg) < 2)
	{
		return FALSE;
	}

	// encoder 2 is MDT's left, encoder 4 its right one
	const CZynMCP23017::TEncoder &Enc = CZynMCP23017::Encoders[Side[0] == 'l' ? 1 : 3];
	u16 A = 1 << Enc.nA, B = 1 << Enc.nB;
	boolean bOK = TRUE;

	if (strcmp (Kind, "enc") == 0)
	{
		int nSteps = atoi (Arg);			// "enc l 3"
		if (nSteps == 0)
		{
			return FALSE;
		}

		// 4 quadrature transitions per detent (as recorded on the device)
		__atomic_add_fetch (&m_EncInject[Side[0] == 'l' ? 0 : 1].nPending, 4 * nSteps,
				    __ATOMIC_RELEASE);
	}
	else if (strcmp (Kind, "push") == 0)
	{
		bOK &= AddFrame (1 << Enc.nSwitch, strcmp (Arg, "long") == 0 ? 1500 : 80);
		bOK &= AddFrame (0, 80);
	}
	else if (strcmp (Kind, "goto") == 0)
	{
		__atomic_store_n (&s_nShortcut, 1000 + atoi (Side), __ATOMIC_RELEASE);
	}
	else if (strcmp (Kind, "s") == 0)
	{
		int n = atoi (Side);
		if (n < 1 || n > 4)
		{
			return FALSE;
		}

		bOK &= AddFrame (1 << CZynMCP23017::Switches[n - 1], 50);
		bOK &= AddFrame (0, 60);
	}
	else
	{
		return FALSE;
	}

	return bOK;
}

// Gray code cycle of (A, B); +1 = A changes first
static const unsigned QuadratureCycle[4] = { 3, 1, 0, 2 };	// 11 01 00 10

void CMDTInput::UpdateEncoderInject (unsigned nIndex, const CZynMCP23017::TEncoder &Enc, u16 *pState)
{
	TEncoderInject *p = &m_EncInject[nIndex];
	unsigned nHW = ((*pState >> Enc.nA) & 1) << 1 | ((*pState >> Enc.nB) & 1);

	if (p->nWait)
	{
		p->nWait--;
	}
	else
	{
		int nPending = __atomic_load_n (&p->nPending, __ATOMIC_ACQUIRE);
		if (nPending != 0)
		{
			unsigned nAB = p->bActive ? p->nAB : nHW;
			unsigned i = 0;
			while (QuadratureCycle[i] != nAB)
			{
				i++;
			}

			int nDir = nPending > 0 ? 1 : -1;
			p->nAB = QuadratureCycle[(i + 4 + nDir) % 4];
			p->bActive = TRUE;
			p->nWait = 3;
			__atomic_sub_fetch (&p->nPending, nDir, __ATOMIC_RELEASE);
		}
		else if (p->bActive && p->nAB == nHW)
		{
			p->bActive = FALSE;	// back on the hardware's detent
		}
	}

	if (p->bActive)
	{
		u16 usMask = 1 << Enc.nA | 1 << Enc.nB;
		u16 usValue = (p->nAB >> 1) << Enc.nA | (p->nAB & 1) << Enc.nB;
		*pState = (*pState & ~usMask) | usValue;
	}
}
